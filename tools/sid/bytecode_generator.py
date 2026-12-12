# SID bytecode generation from processed MIDI events

from sid_constants import (
    CLOCK_NTSC, CLOCK_PAL, MODE_MAX_QUALITY, MODE_QUALITY, MODE_BALANCED,
    MODE_COMPRESSED, MODE_MAX_COMPRESSION,
    FREQ_LO_1, FREQ_HI_1, PW_LO_1, PW_HI_1, CTRL_1, AD_1, SR_1,
    WAVE_GATE, WAVE_PULSE, WAVE_TEST, WAVE_SYNC, WAVE_RING, WAVE_TRI,
    CUTOFF_LO, CUTOFF_HI, RESON_FILT, MODE_VOL,
    FILT_LP, FILT_BP, FILT_HP, FILT_OFF3,
    get_voice_offset, freq_for_note,
)
from instruments import get_instrument_params
import math


SID_RELEASE_TIMES = [
    0.006,  # 0: 6 ms
    0.024,  # 1: 24 ms
    0.048,  # 2: 48 ms
    0.072,  # 3: 72 ms
    0.114,  # 4: 114 ms
    0.168,  # 5: 168 ms
    0.204,  # 6: 204 ms
    0.240,  # 7: 240 ms
    0.300,  # 8: 300 ms
    0.750,  # 9: 750 ms
    1.500,  # 10: 1.5 s
    2.400,  # 11: 2.4 s
    3.000,  # 12: 3.0 s
    9.000,  # 13: 9.0 s
    15.000, # 14: 15.0 s
    24.000, # 15: 24.0 s
]


class Voice:
    def __init__(self, index):
        self.index = index
        self.note = None
        self.channel = None
        self.role = 'harmony'
        self.start_time = 0.0
        self.active = False
        self.released = False
        self.release_timer = 0.0
        self.max_release_time = 0.05
        self.priority_score = 0
        self.wave = WAVE_PULSE
        self.arpeggio_notes = []
        self.arp_index = 0
        self.arp_counter = 0
        self.pwm_counter = 0
        self.pwm_val = 0x800
        self.pwm_dir = 1
        self.features = []
        self.is_modulator = False
        self.sync_active = False
        self.ring_active = False
        self.mod_uses_dedicated = False
        self.sync_sweep_semitones = 0.0
        self.ring_mod_offset = -12
        self.filter_enabled = False
        self.filter_mode = FILT_LP
        self.filter_res = 0x40
        self.cutoff_base_hz = 1000.0
        self.filter_env_type = None
        self.filter_env_timer = 0.0
        self.filter_env_dur = 0.15
        self.filter_sweep_amount = 0.0

    def reset_filter(self):
        self.filter_enabled = False
        self.filter_mode = FILT_LP
        self.filter_res = 0x40
        self.cutoff_base_hz = 1000.0
        self.filter_env_type = None
        self.filter_env_timer = 0.0
        self.filter_env_dur = 0.15
        self.filter_sweep_amount = 0.0


class BytecodeGenerator:
    def __init__(self, events, mode, chip="8580", system="NTSC", bass_channel=-1, melody_channel=-1, noise_channel=-1, clock=None, cpu_clock=None, sid_clock=None, custom_wave_overrides=None):
        self.events = events
        self.mode = mode
        self.chip = chip
        self.system = system
        self.bass_channel = bass_channel
        self.melody_channel = melody_channel
        self.noise_channel = noise_channel
        self.custom_wave_overrides = custom_wave_overrides or {}
        self.channel_custom_pw = {}
        self.voices = [Voice(i) for i in range(1, 4)]
        self.sid_state = [-1] * 25
        if sid_clock is not None:
            self.sid_clock = float(sid_clock)
        else:
            self.sid_clock = CLOCK_PAL if system == "PAL" else CLOCK_NTSC

        if cpu_clock is not None:
            self.cpu_clock = float(cpu_clock)
        elif clock is not None:
            self.cpu_clock = float(clock)
        else:
            self.cpu_clock = 1000000.0

    def _freq_to_cutoff_dac(self, hz):
        if self.chip == "6581":
            dac = int(2047.0 * math.pow(hz / 12500.0, 0.4))
        else:
            dac = int((hz / 12500.0) * 2047.0)
        dac = max(0, min(2047, dac))
        return min(2040, (dac + 4) & ~0x07)

    def _emit_reg(self, bytecode, reg, val):
        if self.sid_state[reg] != val:
            bytecode.extend([reg, val])
            self.sid_state[reg] = val

    def _prev_voice(self, v):
        return self.voices[(v.index - 2) % 3]

    def _next_voice(self, v):
        return self.voices[v.index % 3]

    @staticmethod
    def _is_metallic_ring(prog, channel):
        return channel == 9 or prog in (14, 15) or (96 <= prog <= 103) or (112 <= prog <= 119)

    def _release_modulator(self, bytecode, mod):
        mod.is_modulator = False
        base = get_voice_offset(mod.index)
        self._emit_reg(bytecode, base + FREQ_LO_1, 0)
        self._emit_reg(bytecode, base + FREQ_HI_1, 0)
        self._emit_reg(bytecode, base + CTRL_1, 0x00)

    def _disengage_modulation(self, bytecode, slave):
        if not (slave.sync_active or slave.ring_active):
            return
        slave.sync_active = False
        slave.ring_active = False
        slave.mod_uses_dedicated = False
        slave.sync_sweep_semitones = 0.0
        slave.wave &= ~(WAVE_SYNC | WAVE_RING)
        if slave.active:
            base = get_voice_offset(slave.index)
            if not slave.released and slave.note is not None:
                freq = max(0, min(0xFFFF, freq_for_note(slave.note, self.sid_clock)))
                self._emit_reg(bytecode, base + FREQ_LO_1, freq & 0xFF)
                self._emit_reg(bytecode, base + FREQ_HI_1, (freq >> 8) & 0xFF)
            ctrl = (slave.wave | WAVE_GATE) if not slave.released else (slave.wave & ~WAVE_GATE)
            self._emit_reg(bytecode, base + CTRL_1, ctrl)

    def generate(self):
        """Generate and return the SID bytecode array from the event list."""
        print(f"Generating Bytecode from {len(self.events)} events...")
        bytecode = []

        # Init SID
        self._emit_reg(bytecode, MODE_VOL, 0x0F)

        # Reset Voices
        for i in range(1, 4):
            base = get_voice_offset(i)
            self._emit_reg(bytecode, base + CTRL_1, 0x00) # Gate Off
            self._emit_reg(bytecode, base + AD_1, 0x00)
            self._emit_reg(bytecode, base + SR_1, 0x00)

            # Reset Python Voice State
            self.voices[i-1].arpeggio_notes = []
            self.voices[i-1].arp_index = 0
            self.voices[i-1].arp_counter = 0
            self.voices[i-1].pwm_val = 0x0800
            self.voices[i-1].pwm_dir = 1
            self.voices[i-1].features = []
            self.voices[i-1].is_modulator = False
            self.voices[i-1].sync_active = False
            self.voices[i-1].ring_active = False
            self.voices[i-1].mod_uses_dedicated = False
            self.voices[i-1].sync_sweep_semitones = 0.0
            self.voices[i-1].ring_mod_offset = -12
            self.voices[i-1].reset_filter()

        # Max Quality/Quality: High (0.04s), Compressed/Max: Low (0.10s), else Mid (0.08s)
        if self.mode in [MODE_MAX_QUALITY, MODE_QUALITY]:
            EFFECT_STEP = 0.04
        elif self.mode in [MODE_COMPRESSED, MODE_MAX_COMPRESSION]:
            EFFECT_STEP = 0.10
        else:
            EFFECT_STEP = 0.08

        self.next_arp_time = 0.0
        self.next_pwm_time = 0.0

        import math

        channel_patches = {}
        channel_vol = {i: 100 for i in range(16)}
        channel_expr = {i: 127 for i in range(16)}
        channel_mod = {i: 0 for i in range(16)}
        channel_pitchbend = {i: 0 for i in range(16)}
        channel_pitchbend_range = {i: 2 for i in range(16)}
        channel_rpn_msb = {i: 127 for i in range(16)}
        channel_rpn_lsb = {i: 127 for i in range(16)}
        channel_cc74 = {i: 64 for i in range(16)}
        channel_cc71 = {i: 64 for i in range(16)}

        def update_filter_routing():
            filtered_voices = [v for v in self.voices if v.active and v.filter_enabled]
            curr_vol_mode = self.sid_state[MODE_VOL]
            if curr_vol_mode == -1:
                curr_vol_mode = 0x0F
            vol = curr_vol_mode & 0x0F

            if not filtered_voices:
                self._emit_reg(bytecode, RESON_FILT, 0x00)
                self._emit_reg(bytecode, MODE_VOL, vol)
                return

            lead_v = max(filtered_voices, key=lambda v: v.priority_score)
            routed_voices = [
                v for v in filtered_voices
                if v.index == lead_v.index or (
                    v.filter_mode == lead_v.filter_mode and
                    v.filter_env_type is None and
                    lead_v.filter_env_type is None and
                    abs(v.cutoff_base_hz - lead_v.cutoff_base_hz) < 100.0
                )
            ]
            filt_route = sum(1 << (v.index - 1) for v in routed_voices)
            filt_mode = lead_v.filter_mode or FILT_LP

            ch = getattr(lead_v, 'channel', 0)
            cc71 = channel_cc71.get(ch, 64)
            base_nibble = (lead_v.filter_res >> 4) & 0x0F
            res_nibble = max(0, min(15, int(round(base_nibble * (cc71 / 64.0)))))
            if len(routed_voices) > 1:
                res_nibble = min(3, res_nibble)

            if self.voices[2].active and "filter_off3" in getattr(self.voices[2], 'features', []):
                filt_mode |= FILT_OFF3

            self._emit_reg(bytecode, RESON_FILT, ((res_nibble << 4) & 0xF0) | filt_route)
            self._emit_reg(bytecode, MODE_VOL, (filt_mode & 0xF0) | vol)

        current_time = 0.0
        emitted_total_cycles = 0.0

        def advance_time(target_time):
            nonlocal current_time, emitted_total_cycles
            if target_time <= current_time:
                return

            dt = target_time - current_time
            target_cycles = round(target_time * self.cpu_clock)

            has_effects = False
            for v in self.voices:
                if v.active:
                    ch = getattr(v, 'channel', 0)
                    if (bool(getattr(v, 'kick_slide_notes', [])) or
                        len(getattr(v, 'arpeggio_notes', [])) > 1 or "pwm_sweep" in getattr(v, 'features', []) or
                        "vibrato" in getattr(v, 'features', []) or channel_pitchbend.get(ch, 0) != 0 or
                        channel_mod.get(ch, 0) > 0 or getattr(v, 'released', False) or v.sync_active or
                        (v.filter_enabled and (v.filter_env_type is not None or "filter_lfo" in getattr(v, 'features', [])))):
                        has_effects = True
                        break

            if not has_effects:
                needed_cycles = target_cycles - emitted_total_cycles
                if needed_cycles > 0:
                    loops = int(needed_cycles / 15.0)
                    emitted_total_cycles += loops * 15.0
                    while loops > 0:
                        cur = min(loops, 0xFFFF)
                        lo = cur & 0xFF
                        hi = (cur >> 8) & 0xFF
                        if cur <= 0xFF:
                            bytecode.extend([0x82, lo])
                        else:
                            bytecode.extend([0x81, lo, hi])
                        loops -= cur
                current_time = target_time
                return

            remaining_dt = dt
            step_dt = EFFECT_STEP
            accumulated_step_cycles = 0.0

            while remaining_dt > 0:
                step = min(remaining_dt, step_dt)
                remaining_dt -= step
                step_cycles = step * self.cpu_clock
                accumulated_step_cycles += step_cycles

                prev_len = len(bytecode)

                for v in self.voices:
                    if not v.active:
                        continue
                    if getattr(v, 'released', False):
                        v.release_timer += step
                        if v.release_timer >= getattr(v, 'max_release_time', 0.1):
                            v.active = False
                            v.released = False
                            if v.mod_uses_dedicated:
                                self._release_modulator(bytecode, self._prev_voice(v))
                            v.sync_active = False
                            v.ring_active = False
                            v.mod_uses_dedicated = False
                            v.sync_sweep_semitones = 0.0
                            nxt = self._next_voice(v)
                            if nxt.active and (nxt.sync_active or nxt.ring_active) and not nxt.mod_uses_dedicated:
                                v.is_modulator = True
                                nxt.mod_uses_dedicated = True
                            v.reset_filter()
                            update_filter_routing()
                        continue

                    base = get_voice_offset(v.index)
                    ch = getattr(v, 'channel', 0)

                    # 1. Pitch Update (Arp, Bend, Vibrato)
                    mod_val = channel_mod.get(ch, 0) / 127.0
                    bumped_arp = False
                    if getattr(v, 'kick_slide_notes', []):
                        kn = v.kick_slide_notes.pop(0)
                        v.note = kn
                        kfreq = freq_for_note(kn, self.sid_clock)
                        if kfreq > 0xFFFF: kfreq = 0xFFFF
                        self._emit_reg(bytecode, base + FREQ_LO_1, int(kfreq) & 0xFF)
                        self._emit_reg(bytecode, base + FREQ_HI_1, (int(kfreq) >> 8) & 0xFF)
                    else:
                        note = getattr(v, 'note', 60)
                        is_arp = len(getattr(v, 'arpeggio_notes', [])) > 1
                        if is_arp:
                            v.arp_index = (v.arp_index + 1) % len(v.arpeggio_notes)
                            note = v.arpeggio_notes[v.arp_index]

                        pb = channel_pitchbend.get(ch, 0)
                        pb_range = channel_pitchbend_range.get(ch, 2)
                        semitones_shift = (pb / 8192.0) * pb_range

                        if mod_val == 0 and "vibrato" in getattr(v, 'features', []):
                            v.pwm_counter += 1
                            if v.pwm_counter >= 2 and ch == self.melody_channel:
                                is_highest = True
                                for other_v in self.voices:
                                    if other_v.active and other_v.index != v.index and getattr(other_v, 'channel', -1) == ch:
                                        if getattr(other_v, 'note', 0) > getattr(v, 'note', 0):
                                            is_highest = False
                                            break
                                if is_highest:
                                    mod_val = 0.3

                        vib_semitones = 0.0
                        if mod_val > 0:
                            v.arp_counter += 1
                            bumped_arp = True
                            lfo_phase = v.arp_counter * 0.5
                            vib_semitones = math.sin(lfo_phase) * 0.5 * mod_val
                            vib_semitones = round(vib_semitones * 16.0) / 16.0

                        if v.sync_active:
                            v.sync_sweep_semitones = max(2.0, v.sync_sweep_semitones - step * 36.0)
                            if not bumped_arp:
                                v.arp_counter += 1
                                bumped_arp = True
                            shimmer = 0.75 * math.sin(v.arp_counter * 0.6) if v.sync_sweep_semitones <= 2.5 else 0.0
                            freq = max(1, min(0xFFFF, freq_for_note(note + semitones_shift + vib_semitones + v.sync_sweep_semitones + shimmer, self.sid_clock)))
                            self._emit_reg(bytecode, base + FREQ_LO_1, int(freq) & 0xFF)
                            self._emit_reg(bytecode, base + FREQ_HI_1, (int(freq) >> 8) & 0xFF)
                            if v.mod_uses_dedicated and (semitones_shift != 0.0 or vib_semitones != 0.0 or is_arp):
                                mod_base = get_voice_offset(self._prev_voice(v).index)
                                mod_freq = max(1, min(0xFFFF, freq_for_note(note + semitones_shift + vib_semitones, self.sid_clock)))
                                self._emit_reg(bytecode, mod_base + FREQ_LO_1, int(mod_freq) & 0xFF)
                                self._emit_reg(bytecode, mod_base + FREQ_HI_1, (int(mod_freq) >> 8) & 0xFF)
                        else:
                            if semitones_shift != 0.0 or vib_semitones != 0.0 or is_arp:
                                freq = freq_for_note(note + semitones_shift + vib_semitones, self.sid_clock)
                                if freq < 0: freq = 0
                                if freq > 0xFFFF: freq = 0xFFFF
                                self._emit_reg(bytecode, base + FREQ_LO_1, int(freq) & 0xFF)
                                self._emit_reg(bytecode, base + FREQ_HI_1, (int(freq) >> 8) & 0xFF)
                            if v.ring_active and v.mod_uses_dedicated and (semitones_shift != 0.0 or vib_semitones != 0.0 or is_arp):
                                mod_base = get_voice_offset(self._prev_voice(v).index)
                                mod_freq = max(1, min(0xFFFF, freq_for_note(max(12.0, min(115.0, note + semitones_shift + vib_semitones + v.ring_mod_offset)), self.sid_clock)))
                                self._emit_reg(bytecode, mod_base + FREQ_LO_1, int(mod_freq) & 0xFF)
                                self._emit_reg(bytecode, mod_base + FREQ_HI_1, (int(mod_freq) >> 8) & 0xFF)

                    # 2. PWM Sweep
                    if "pwm_sweep" in getattr(v, 'features', []) and not getattr(v, 'released', False):
                        cur = getattr(v, 'pwm_val', 0x800)
                        d = getattr(v, 'pwm_dir', 1)
                        cur += (128 * d)
                        if cur > 0x0E00:
                            cur = 0x0E00
                            v.pwm_dir = -1
                        elif cur < 0x0200:
                            cur = 0x0200
                            v.pwm_dir = 1
                        v.pwm_val = cur
                        self._emit_reg(bytecode, base + PW_LO_1, cur & 0xFF)
                        self._emit_reg(bytecode, base + PW_HI_1, (cur >> 8) & 0xFF)

                    # 3. Filter Envelope Timer & LFO Advance
                    if v.filter_enabled:
                        v.filter_env_timer += step
                        if not bumped_arp and (v.filter_env_type == 'lfo' or "filter_lfo" in getattr(v, 'features', [])):
                            v.arp_counter += 1

                # 4. Filter Cutoff Envelope & Sweeps
                filtered_voices = [v for v in self.voices if v.active and v.filter_enabled]
                if filtered_voices:
                    lead_v = max(filtered_voices, key=lambda v: v.priority_score)
                    hz = lead_v.cutoff_base_hz
                    if lead_v.filter_env_type == 'pluck':
                        decay = (1.0 - min(1.0, lead_v.filter_env_timer / lead_v.filter_env_dur)) ** 2
                        hz = lead_v.cutoff_base_hz + lead_v.filter_sweep_amount * decay
                        if lead_v.filter_env_timer >= lead_v.filter_env_dur:
                            lead_v.filter_env_type = None
                    elif lead_v.filter_env_type == 'swell':
                        t = min(1.0, lead_v.filter_env_timer / lead_v.filter_env_dur)
                        hz = lead_v.cutoff_base_hz + lead_v.filter_sweep_amount * t
                        if lead_v.filter_env_timer >= lead_v.filter_env_dur:
                            lead_v.filter_env_type = None

                    if lead_v.filter_env_type == 'lfo' or "filter_lfo" in getattr(lead_v, 'features', []):
                        hz *= (1.0 + 0.25 * math.sin(lead_v.arp_counter * 0.4))
                    elif channel_mod.get(getattr(lead_v, 'channel', 0), 0) > 0:
                        mod_depth = (channel_mod.get(getattr(lead_v, 'channel', 0), 0) / 127.0) * 0.25
                        hz *= (1.0 + mod_depth * math.sin(lead_v.arp_counter * 0.4))

                    ch = getattr(lead_v, 'channel', 0)
                    cc74 = channel_cc74.get(ch, 64)
                    hz *= (cc74 / 64.0)
                    target_hz = max(30.0, min(12000.0, hz))

                    dac_val = self._freq_to_cutoff_dac(target_hz)
                    self._emit_reg(bytecode, CUTOFF_LO, dac_val & 0x07)
                    if self.sid_state[CUTOFF_HI] == -1 or abs((dac_val >> 3) - self.sid_state[CUTOFF_HI]) >= 1:
                        self._emit_reg(bytecode, CUTOFF_HI, (dac_val >> 3) & 0xFF)

                if len(bytecode) > prev_len:
                    new_writes = bytecode[prev_len:]
                    del bytecode[prev_len:]

                    loops = int(accumulated_step_cycles / 15.0)
                    emitted_total_cycles += loops * 15.0
                    accumulated_step_cycles -= loops * 15.0
                    while loops > 0:
                        c = min(loops, 0xFFFF)
                        lo = c & 0xFF
                        hi = (c >> 8) & 0xFF
                        if c <= 0xFF:
                            bytecode.extend([0x82, lo])
                        else:
                            bytecode.extend([0x81, lo, hi])
                        loops -= c
                    bytecode.extend(new_writes)

            rem_cycles = target_cycles - emitted_total_cycles
            if rem_cycles > 0:
                loops = int(rem_cycles / 15.0)
                emitted_total_cycles += loops * 15.0
                while loops > 0:
                    c = min(loops, 0xFFFF)
                    lo = c & 0xFF
                    hi = (c >> 8) & 0xFF
                    if c <= 0xFF:
                        bytecode.extend([0x82, lo])
                    else:
                        bytecode.extend([0x81, lo, hi])
                    loops -= c

            current_time = target_time

        for ev in self.events:
            advance_time(ev['time'])

            if ev['type'] == 'program_change':
                channel_patches[ev['channel']] = ev['program']
                if ev['program'] not in (128, 129, 130):
                    self.channel_custom_pw[ev['channel']] = None

            elif ev['type'] == 'control_change':
                ch = ev['channel']
                ctrl = ev['control']
                val = ev['value']
                if ctrl in (7, 11): # Volume / Expression
                    patch = channel_patches.get(ch, 0)
                    if 128 <= patch <= 130:
                        if ctrl == 7:
                            sustain = val >> 3
                            sr = (sustain << 4) | 0x00
                            for v in self.voices:
                                if getattr(v, 'channel', -1) == ch and v.active:
                                    base = get_voice_offset(v.index)
                                    self._emit_reg(bytecode, base + SR_1, sr)
                    else:
                        if ctrl == 7:
                            channel_vol[ch] = val
                        else:
                            channel_expr[ch] = val
                        scale = (channel_vol[ch] / 100.0) * (channel_expr[ch] / 127.0)
                        for v in self.voices:
                            if getattr(v, 'channel', -1) == ch and v.active:
                                base = get_voice_offset(v.index)
                                if ch != 9 and not getattr(v, 'released', False) and self.sid_state[base + SR_1] != -1:
                                    cur_sr = self.sid_state[base + SR_1]
                                    base_sus = getattr(v, 'base_sustain', (cur_sr >> 4) & 0x0F)
                                    new_sus = max(2, min(15, int(round(base_sus * min(1.2, scale)))))
                                    if abs(new_sus - ((cur_sr >> 4) & 0x0F)) >= 2:
                                        self._emit_reg(bytecode, base + SR_1, (new_sus << 4) | (cur_sr & 0x0F))
                elif ctrl == 1: # Modulation
                    channel_mod[ch] = val
                elif ctrl == 71: # Resonance
                    channel_cc71[ch] = val
                    update_filter_routing()
                elif ctrl == 74: # Cutoff / Brightness
                    channel_cc74[ch] = val
                    for v in self.voices:
                        if v.active and v.filter_enabled and getattr(v, 'channel', -1) == ch:
                            hz = v.cutoff_base_hz * (val / 64.0)
                            target_hz = max(30.0, min(12000.0, hz))
                            dac_val = self._freq_to_cutoff_dac(target_hz)
                            self._emit_reg(bytecode, CUTOFF_LO, dac_val & 0x07)
                            self._emit_reg(bytecode, CUTOFF_HI, (dac_val >> 3) & 0xFF)
                            break
                elif ctrl == 101: # RPN MSB
                    channel_rpn_msb[ch] = val
                elif ctrl == 100: # RPN LSB
                    channel_rpn_lsb[ch] = val
                elif ctrl == 6: # Data Entry MSB
                    if channel_rpn_msb.get(ch, 127) == 0 and channel_rpn_lsb.get(ch, 127) == 0:
                        channel_pitchbend_range[ch] = val
                elif ctrl == 14: # Custom PW (NSF)
                    # 0: 12.5%, 1: 25%, 2: 50%, 3: 25% negated
                    duty_map = {0: 0x0200, 1: 0x0400, 2: 0x0800, 3: 0x0C00}
                    pw_val = duty_map.get(val, 0x0800)
                    self.channel_custom_pw[ch] = pw_val
                    for v in self.voices:
                        if v.active and getattr(v, 'channel', None) == ch:
                            v.pwm_val = pw_val
                            base = get_voice_offset(v.index)
                            self._emit_reg(bytecode, base + PW_LO_1, pw_val & 0xFF)
                            self._emit_reg(bytecode, base + PW_HI_1, (pw_val >> 8) & 0xFF)

            elif ev['type'] == 'pitchwheel':
                ch = ev['channel']
                channel_pitchbend[ch] = ev['pitch']

            elif ev['type'] == 'note_on' or ev['type'] == 'arpeggio_on':
                notes = []
                note_val = 0
                if ev['type'] == 'arpeggio_on':
                    notes = ev['notes']
                    note_val = notes[-1] # Use highest note for priority
                else:
                    notes = [ev['note']]
                    note_val = ev['note']

                prog = channel_patches.get(ev['channel'], 0)
                raw_vel = ev.get('velocity', 100)
                if prog in (128, 129, 130):
                    vel = raw_vel
                else:
                    ch_scale = (channel_vol.get(ev['channel'], 100) / 100.0) * (channel_expr.get(ev['channel'], 127) / 127.0)
                    vel = max(1, min(127, int(round(raw_vel * ch_scale))))
                role = ev.get('role')
                wave, ad, sr, pw, features = get_instrument_params(prog, ev['channel'], note_val, vel, self.chip)
                if self.channel_custom_pw.get(ev['channel']) is not None and (wave & WAVE_PULSE):
                    pw = self.channel_custom_pw[ev['channel']]
                if ev['channel'] in self.custom_wave_overrides and self.custom_wave_overrides[ev['channel']] != 0:
                    wave = self.custom_wave_overrides[ev['channel']]
                    if self.chip == "6581" and (wave & 0x80) and (wave != 0x80):
                        wave = 0x80

                v = self._allocate_voice(note_val, ev['channel'], ev['time'], features, role)
                if v:
                    if v.mod_uses_dedicated:
                        self._release_modulator(bytecode, self._prev_voice(v))
                    v.sync_active = False
                    v.ring_active = False
                    v.mod_uses_dedicated = False
                    v.sync_sweep_semitones = 0.0
                    if v.is_modulator:
                        v.is_modulator = False
                        self._disengage_modulation(bytecode, self._next_voice(v))
                    elif self._next_voice(v).active and (self._next_voice(v).sync_active or self._next_voice(v).ring_active):
                        self._disengage_modulation(bytecode, self._next_voice(v))

                    v.note = note_val
                    v.channel = ev['channel']
                    v.role = role if role else ('melody' if ev['channel'] == self.melody_channel else ('bass' if ev['channel'] == self.bass_channel else ('percussion' if ev['channel'] == 9 else 'harmony')))
                    if v.role == 'harmony' and ev['channel'] != 9 and prog not in (128, 129, 130):
                        sus = max(4, min(12, ((sr >> 4) & 0x0F) - 2))
                        sr = (sus << 4) | (sr & 0x0F)
                    v.base_sustain = (sr >> 4) & 0x0F
                    v.active = True
                    v.start_time = ev['time']
                    v.priority_score = self._get_priority(note_val, ev['channel'], ev['time'], v.role)
                    v.released = False
                    v.release_timer = 0.0
                    v.max_release_time = SID_RELEASE_TIMES[sr & 0x0F]
                    v.arpeggio_notes = notes
                    v.arp_index = 0
                    v.arp_counter = 0
                    v.pwm_counter = 0

                    base = get_voice_offset(v.index)
                    trig_note = min(95, note_val + 14) if "kick_slide" in features else notes[0]
                    v.kick_slide_notes = [min(95, note_val + 7), note_val] if "kick_slide" in features else []

                    explicit_override = self.custom_wave_overrides.get(ev['channel'], 0)
                    wants_sync = ("hard_sync" in features) or ((explicit_override & WAVE_SYNC) != 0)
                    wants_ring = ((("ring_mod" in features) and not wants_sync) or ((explicit_override & WAVE_RING) != 0))
                    wants_test = ("test_reset" in features) or ((explicit_override & WAVE_TEST) != 0)
                    mod = self._prev_voice(v)

                    if not (128 <= prog <= 130) or (explicit_override & (WAVE_SYNC | WAVE_RING)):
                        if not mod.active and not mod.is_modulator:
                            if wants_sync or wants_ring:
                                mod.is_modulator = True
                                mod.active = False
                                mod.released = False
                                mod_base = get_voice_offset(mod.index)
                                self._emit_reg(bytecode, mod_base + AD_1, 0x00)
                                self._emit_reg(bytecode, mod_base + SR_1, 0x00)
                                self._emit_reg(bytecode, mod_base + CTRL_1, WAVE_TEST)
                                if wants_sync:
                                    v.sync_active = True
                                    v.mod_uses_dedicated = True
                                    v.sync_sweep_semitones = 7.0 if prog in (62, 63) else 12.0
                                    mod_freq = max(1, min(0xFFFF, freq_for_note(trig_note, self.sid_clock)))
                                    self._emit_reg(bytecode, mod_base + FREQ_LO_1, mod_freq & 0xFF)
                                    self._emit_reg(bytecode, mod_base + FREQ_HI_1, (mod_freq >> 8) & 0xFF)
                                elif wants_ring:
                                    v.ring_active = True
                                    v.mod_uses_dedicated = True
                                    v.ring_mod_offset = 6 if self._is_metallic_ring(prog, ev['channel']) else -12
                                    mod_note = max(12, min(115, trig_note + v.ring_mod_offset))
                                    mod_freq = max(1, min(0xFFFF, freq_for_note(mod_note, self.sid_clock)))
                                    self._emit_reg(bytecode, mod_base + FREQ_LO_1, mod_freq & 0xFF)
                                    self._emit_reg(bytecode, mod_base + FREQ_HI_1, (mod_freq >> 8) & 0xFF)
                        elif mod.active and not mod.released and mod.note is not None:
                            if wants_sync and notes[0] >= mod.note and (notes[0] - mod.note) in (0, 12, 24) and mod.channel != 9:
                                v.sync_active = True
                                v.mod_uses_dedicated = False
                                v.sync_sweep_semitones = 7.0
                            elif wants_ring and (self._is_metallic_ring(prog, ev['channel']) or (mod.channel != 9 and (notes[0] - mod.note) % 12 in (0, 7))):
                                v.ring_active = True
                                v.mod_uses_dedicated = False

                    eff_wave = wave & ~(WAVE_SYNC | WAVE_RING | WAVE_TEST | WAVE_GATE)
                    if v.sync_active:
                        eff_wave |= WAVE_SYNC
                    if v.ring_active:
                        eff_wave |= WAVE_RING | WAVE_TRI
                    if v.sync_active:
                        freq = max(1, min(0xFFFF, freq_for_note(trig_note + v.sync_sweep_semitones, self.sid_clock)))
                    else:
                        freq = min(0xFFFF, freq_for_note(trig_note, self.sid_clock))
                    v.wave = eff_wave
                    v.features = features
                    v.pwm_val = pw
                    v.pwm_dir = 1

                    # 2. Setup Registers
                    self._emit_reg(bytecode, base + AD_1, ad)
                    self._emit_reg(bytecode, base + SR_1, sr)

                    # Pulse Width
                    if wave & (WAVE_PULSE | WAVE_TEST):
                        self._emit_reg(bytecode, base + PW_LO_1, pw & 0xFF)
                        self._emit_reg(bytecode, base + PW_HI_1, (pw >> 8) & 0xFF)

                    # Filter Setup
                    has_filt = any(f in features for f in ["bass_filter", "velocity_filter", "filter_pluck", "filter_brass", "filter_lfo", "lead_filter", "pad_filter", "filter_hp", "filter_bp"])
                    if has_filt:
                        v.filter_enabled = True
                        if "filter_hp" in features:
                            v.filter_mode = FILT_HP
                        elif "filter_bp" in features:
                            v.filter_mode = FILT_BP
                        else:
                            v.filter_mode = FILT_LP

                        if "bass_filter" in features or "lead_filter" in features:
                            v.filter_res = 0x50
                        elif "filter_bp" in features:
                            v.filter_res = 0x40
                        else:
                            v.filter_res = 0x30

                        if "filter_pluck" in features:
                            v.cutoff_base_hz = 800.0
                            v.filter_sweep_amount = 2500.0 + (vel / 127.0) * 1000.0
                            v.filter_env_dur = 0.15
                            v.filter_env_type = 'pluck'
                        elif "filter_brass" in features:
                            v.cutoff_base_hz = 800.0
                            v.filter_sweep_amount = 2000.0
                            v.filter_env_dur = 0.25
                            v.filter_env_type = 'swell'
                        elif "filter_bp" in features:
                            v.cutoff_base_hz = 1200.0
                            v.filter_sweep_amount = 2000.0
                            v.filter_env_dur = 0.10
                            v.filter_env_type = 'pluck'
                        elif "filter_hp" in features:
                            v.cutoff_base_hz = 5000.0
                            v.filter_sweep_amount = 0.0
                            v.filter_env_dur = 0.10
                            v.filter_env_type = None
                        elif "bass_filter" in features:
                            v.cutoff_base_hz = 800.0
                            v.filter_sweep_amount = 2500.0 + (vel / 127.0) * 1000.0
                            v.filter_env_dur = 0.15
                            v.filter_env_type = 'pluck'
                        elif "lead_filter" in features or "pad_filter" in features:
                            v.cutoff_base_hz = 2000.0 if "lead_filter" in features else 1500.0
                            if "velocity_filter" in features:
                                v.cutoff_base_hz += (vel / 127.0) * 1500.0
                            v.filter_sweep_amount = 0.0
                            v.filter_env_dur = 0.15
                            v.filter_env_type = 'lfo' if "filter_lfo" in features else None
                        elif "velocity_filter" in features:
                            v.cutoff_base_hz = 300.0 + (vel / 127.0) * 6000.0
                            v.filter_sweep_amount = 0.0
                            v.filter_env_dur = 0.15
                            v.filter_env_type = 'lfo' if "filter_lfo" in features else None
                        else:
                            v.cutoff_base_hz = 1000.0
                            v.filter_sweep_amount = 0.0
                            v.filter_env_dur = 0.15
                            v.filter_env_type = 'lfo' if "filter_lfo" in features else None

                        v.filter_env_timer = 0.0

                        filtered_voices = [fv for fv in self.voices if fv.active and fv.filter_enabled]
                        lead_v = max(filtered_voices, key=lambda fv: fv.priority_score) if filtered_voices else v
                        if lead_v.index == v.index:
                            initial_hz = v.cutoff_base_hz
                            if v.filter_env_type == 'pluck':
                                initial_hz += v.filter_sweep_amount
                            cc74 = channel_cc74.get(ev['channel'], 64)
                            initial_hz *= (cc74 / 64.0)
                            initial_hz = max(30.0, min(12000.0, initial_hz))
                            dac_val = self._freq_to_cutoff_dac(initial_hz)
                            self._emit_reg(bytecode, CUTOFF_LO, dac_val & 0x07)
                            self._emit_reg(bytecode, CUTOFF_HI, (dac_val >> 3) & 0xFF)

                        update_filter_routing()
                    else:
                        v.reset_filter()
                        update_filter_routing()

                    # 3. Trigger
                    emit_test = v.sync_active or v.ring_active or (wants_test and (self.mode != MODE_MAX_COMPRESSION or self.chip == "6581"))
                    if emit_test:
                        self._emit_reg(bytecode, base + CTRL_1, WAVE_TEST)
                    if v.mod_uses_dedicated:
                        self._emit_reg(bytecode, get_voice_offset(mod.index) + CTRL_1, 0x00)
                    cmd = 0x90 + (v.index - 1)
                    f_lo = freq & 0xFF
                    f_hi = (freq >> 8) & 0xFF
                    ctrl_val = eff_wave | WAVE_GATE

                    self.sid_state[base + FREQ_LO_1] = f_lo
                    self.sid_state[base + FREQ_HI_1] = f_hi
                    self.sid_state[base + CTRL_1] = ctrl_val

                    bytecode.extend([cmd, f_lo, f_hi, ctrl_val])

            elif ev['type'] == 'note_off':
                target_note = ev['note']
                target_channel = ev.get('channel', 0)
                for v in self.voices:
                    if v.active and getattr(v, 'channel', -1) == target_channel and not getattr(v, 'released', False):
                        if target_note in getattr(v, 'arpeggio_notes', []) or v.note == target_note:
                            if target_note in getattr(v, 'arpeggio_notes', []):
                                v.arpeggio_notes.remove(target_note)
                                if not v.arpeggio_notes:
                                    v.released = True
                                    v.release_timer = 0.0
                                    base = get_voice_offset(v.index)
                                    release_cmd = v.wave & (~WAVE_GATE)
                                    self.sid_state[base + CTRL_1] = release_cmd
                                    bytecode.extend([0x93 + (v.index - 1)])
                            else:
                                v.released = True
                                v.release_timer = 0.0
                                base = get_voice_offset(v.index)
                                release_cmd = v.wave & (~WAVE_GATE)
                                self.sid_state[base + CTRL_1] = release_cmd
                                bytecode.extend([0x93 + (v.index - 1)])
                            break

        bytecode.append(0xFF)
        return bytecode

    def _get_priority(self, note, channel, now=0, role=None):
        if channel == getattr(self, 'noise_channel', -1):
            return -1000
        score = 0
        if role == 'melody' or channel == self.melody_channel:
            score = 8000
        elif role == 'bass' or (channel == self.bass_channel and channel != self.melody_channel):
            score = 5000
        elif role == 'percussion' or channel == 9:
            score = 3000
        else:
            score = 1000

        if note > 80:
            score += 100
        elif note < 40:
            score += 100

        return score + note

    def _allocate_voice(self, note, channel, time, features=[], role=None):
        is_perc = (channel == 9 or role == 'percussion' or channel == getattr(self, 'noise_channel', -1))
        if is_perc:
            active_perc = sum(1 for v in self.voices if v.active and (v.channel == 9 or v.role == 'percussion' or v.channel == getattr(self, 'noise_channel', -1)))
            if active_perc >= 1:
                mel_or_bass_active = any(v.active and v.role in ['melody', 'bass'] for v in self.voices)
                if mel_or_bass_active:
                    return None

        truly_idle = [v for v in self.voices if not v.active and not v.is_modulator]
        mod_idle = [v for v in self.voices if not v.active and v.is_modulator]

        chosen = None
        if truly_idle:
            if "hard_sync" in features or "ring_mod" in features:
                clean_pair = [v for v in truly_idle if not self._prev_voice(v).active and not self._prev_voice(v).is_modulator]
                if clean_pair:
                    same_ch = [v for v in clean_pair if getattr(v, 'channel', None) == channel]
                    chosen = same_ch[0] if same_ch else clean_pair[0]
            if chosen is None:
                same_ch = [v for v in truly_idle if getattr(v, 'channel', None) == channel]
                chosen = same_ch[0] if same_ch else truly_idle[0]
        elif mod_idle:
            chosen = mod_idle[0]

        if chosen is not None:
            pass
        else:
            incoming_prio = self._get_priority(note, channel, time, role)
            candidates = []

            for v in self.voices:
                if getattr(v, 'released', False):
                    if v.role in ['melody', 'bass'] and v.release_timer < 0.120:
                        if incoming_prio < 5000:
                            continue
                    eff_score = v.priority_score - 30000
                else:
                    eff_score = v.priority_score
                    if (time - v.start_time) < 0.05:
                        eff_score += 5000
                    if getattr(v, 'channel', None) == channel:
                        eff_score -= 2000

                if getattr(v, 'released', False) or incoming_prio > v.priority_score:
                    candidates.append((eff_score, v))

            if not candidates:
                return None

            candidates.sort(key=lambda x: x[0])
            chosen = candidates[0][1]

        return chosen

