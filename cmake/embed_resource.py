#!/usr/bin/env python3
import argparse
import datetime
import os
import re
import struct
import subprocess
import sys
import zlib


def embed_binary(input_file: str, var_name: str, output_header: str, output_cpp: str) -> None:
    data = b""
    if os.path.exists(input_file):
        with open(input_file, "rb") as f:
            data = f.read()
    else:
        print(f"Warning: {input_file} not found, generating empty span.")

    header_name = os.path.basename(output_header)
    header = (
        "#pragma once\n\n"
        "#include <cstdint>\n"
        "#include <span>\n\n"
        f"std::span<const uint8_t> {var_name}() noexcept;\n"
    )

    out = [
        f'#include "{header_name}"\n\n',
        "#include <cstdint>\n",
        "#include <span>\n\n",
    ]

    if data:
        out.append("static const uint8_t kData[] = {\n")
        chunk_size = 16
        for i in range(0, len(data), chunk_size):
            chunk = data[i : i + chunk_size]
            hex_str = ", ".join(f"0x{b:02x}" for b in chunk)
            out.append(f"    {hex_str},\n")
        out.append("};\n\n")
        out.append(f"std::span<const uint8_t> {var_name}() noexcept {{\n")
        out.append("    return kData;\n")
        out.append("}\n")
    else:
        out.append(f"std::span<const uint8_t> {var_name}() noexcept {{\n")
        out.append("    return {};\n")
        out.append("}\n")

    os.makedirs(os.path.dirname(os.path.abspath(output_header)), exist_ok=True)
    with open(output_header, "w", encoding="utf-8") as f:
        f.write(header)

    os.makedirs(os.path.dirname(os.path.abspath(output_cpp)), exist_ok=True)
    with open(output_cpp, "w", encoding="utf-8") as f:
        f.writelines(out)

    print(f"Generated {output_header} and {output_cpp} with {len(data)} bytes.")


def embed_vfs(
    llvm_mos_root: str,
    linker_dir: str,
    libs_dir: str,
    output_header: str,
    output_cpp: str,
    microdos_libs_dir: str | None = None,
) -> None:
    embed_dirs: list[tuple[str, str]] = [
        (linker_dir, "Linker"),
        (libs_dir, "include/Libs"),
    ]

    if microdos_libs_dir and os.path.exists(microdos_libs_dir):
        embed_dirs.append((microdos_libs_dir, "include/Libs"))

    if llvm_mos_root and os.path.exists(llvm_mos_root):
        common_platform = os.path.join(llvm_mos_root, "mos-platform", "common")
        if os.path.exists(common_platform):
            embed_dirs.append((common_platform, "mos-platform/common"))

    files_to_process: list[tuple[str, str]] = []
    for physical_dir, virtual_prefix in embed_dirs:
        if not os.path.exists(physical_dir):
            continue
        for root, _, files in os.walk(physical_dir):
            for fname in files:
                full_path = os.path.join(root, fname)
                rel_path = os.path.relpath(full_path, physical_dir)
                virtual_path = f"{virtual_prefix}/{rel_path}".replace("\\", "/")
                files_to_process.append((full_path, virtual_path))

    header_name = os.path.basename(output_header)
    header = (
        "#pragma once\n\n"
        "#include <cstddef>\n"
        "#include <cstdint>\n"
        "#include <span>\n"
        "#include <string_view>\n\n"
        "struct EmbeddedVfsEntry {\n"
        "    std::string_view path;\n"
        "    const uint8_t* data;\n"
        "    std::size_t compressedSize;\n"
        "    std::size_t rawSize;\n"
        "};\n\n"
        "std::span<const EmbeddedVfsEntry> GetEmbeddedLlvmMosFiles() noexcept;\n"
    )

    out = [
        f'#include "{header_name}"\n\n',
        "#include <cstddef>\n",
        "#include <cstdint>\n",
        "#include <span>\n\n",
    ]

    entries: list[tuple[str, str, int, int]] = []
    chunk_size = 32
    idx = 0
    for full_path, vpath in files_to_process:
        try:
            with open(full_path, "rb") as f:
                raw_data = f.read()
        except OSError:
            continue

        if raw_data:
            compressed = zlib.compress(raw_data, level=9)
            arr_name = f"kVfsData_{idx}"
            idx += 1
            out.append(f"static const uint8_t {arr_name}[] = {{\n")
            for i in range(0, len(compressed), chunk_size):
                chunk = compressed[i : i + chunk_size]
                hex_str = ", ".join(f"0x{b:02x}" for b in chunk)
                out.append(f"    {hex_str},\n")
            out.append("};\n\n")
            entries.append((vpath, arr_name, len(compressed), len(raw_data)))
        else:
            entries.append((vpath, "nullptr", 0, 0))

    if entries:
        out.append("static constexpr EmbeddedVfsEntry kVfsEntries[] = {\n")
        for vpath, arr_name, comp_size, raw_size in entries:
            escaped_path = vpath.replace("\\", "\\\\").replace('"', '\\"')
            out.append(f'    {{"{escaped_path}", {arr_name}, {comp_size}, {raw_size}}},\n')
        out.append("};\n\n")
        out.append("std::span<const EmbeddedVfsEntry> GetEmbeddedLlvmMosFiles() noexcept {\n")
        out.append("    return kVfsEntries;\n")
        out.append("}\n")
    else:
        out.append("std::span<const EmbeddedVfsEntry> GetEmbeddedLlvmMosFiles() noexcept {\n")
        out.append("    return {};\n")
        out.append("}\n")

    os.makedirs(os.path.dirname(os.path.abspath(output_header)), exist_ok=True)
    with open(output_header, "w", encoding="utf-8") as f:
        f.write(header)

    os.makedirs(os.path.dirname(os.path.abspath(output_cpp)), exist_ok=True)
    with open(output_cpp, "w", encoding="utf-8") as f:
        f.writelines(out)

    print(f"Generated {output_header} and {output_cpp} with {len(entries)} embedded files.")


def embed_shaders(vert_file: str, frag_file: str, output_header: str) -> None:
    with open(vert_file, "r", encoding="utf-8") as f:
        vert_content = f.read()
    with open(frag_file, "r", encoding="utf-8") as f:
        frag_content = f.read()

    content = (
        "#pragma once\n\n"
        f'static const char* kCRTVertSrc = R"glsl(\n{vert_content}\n)glsl";\n\n'
        f'static const char* kCRTFragSrc = R"glsl(\n{frag_content}\n)glsl";\n'
    )

    os.makedirs(os.path.dirname(os.path.abspath(output_header)), exist_ok=True)
    with open(output_header, "w", encoding="utf-8") as f:
        f.write(content)


def _parse_png_chunks(data: bytes) -> tuple[int, int, int, int, int, int, int, bytes]:
    if len(data) < 8 or data[:8] != b"\x89PNG\r\n\x1a\n":
        sys.exit("Invalid PNG signature.")

    pos = 8
    ihdr = None
    idat_chunks: list[bytes] = []
    while pos + 8 <= len(data):
        length, chunk_type = struct.unpack_from(">I4s", data, pos)
        pos += 8
        if pos + length + 4 > len(data):
            sys.exit("Truncated PNG chunk.")
        chunk_data = data[pos : pos + length]
        pos += length + 4
        if chunk_type == b"IHDR":
            if length != 13:
                sys.exit("Invalid PNG IHDR length.")
            ihdr = struct.unpack(">IIBBBBB", chunk_data)
        elif chunk_type == b"IDAT":
            idat_chunks.append(chunk_data)
        elif chunk_type == b"IEND":
            break

    if ihdr is None:
        sys.exit("Missing PNG IHDR chunk.")
    return (*ihdr, b"".join(idat_chunks))


def _decode_png_rgba(png_bytes: bytes) -> tuple[int, int, bytes]:
    width, height, bit_depth, color_type, compression, filter_method, interlace, idat_bytes = _parse_png_chunks(png_bytes)
    if width <= 0 or height <= 0:
        sys.exit(f"Invalid PNG dimensions: {width}x{height}")
    if bit_depth != 8 or color_type not in (2, 6) or compression != 0 or filter_method != 0 or interlace != 0:
        sys.exit(
            f"Unsupported PNG format: {width}x{height} bit_depth={bit_depth} "
            f"color_type={color_type} compression={compression} filter={filter_method} interlace={interlace}"
        )

    bpp = 3 if color_type == 2 else 4
    stride = width * bpp
    raw = zlib.decompress(idat_bytes)
    expected_raw_len = height * (1 + stride)
    if len(raw) != expected_raw_len:
        sys.exit(f"Unexpected decompressed PNG size: {len(raw)} != {expected_raw_len}")

    rgba = bytearray()
    prev: bytearray | None = None
    for y in range(height):
        row_start = y * (1 + stride)
        filt = raw[row_start]
        scanline = raw[row_start + 1 : row_start + 1 + stride]
        recon = bytearray(stride)
        for i in range(stride):
            x = scanline[i]
            a = recon[i - bpp] if i >= bpp else 0
            b = prev[i] if prev is not None else 0
            c = prev[i - bpp] if (prev is not None and i >= bpp) else 0
            if filt == 0:
                val = x
            elif filt == 1:
                val = (x + a) & 0xFF
            elif filt == 2:
                val = (x + b) & 0xFF
            elif filt == 3:
                val = (x + ((a + b) >> 1)) & 0xFF
            elif filt == 4:
                p = a + b - c
                pa = abs(p - a)
                pb = abs(p - b)
                pc = abs(p - c)
                if pa <= pb and pa <= pc:
                    pr = a
                elif pb <= pc:
                    pr = b
                else:
                    pr = c
                val = (x + pr) & 0xFF
            else:
                sys.exit(f"Unsupported PNG scanline filter type: {filt}")
            recon[i] = val

        prev = recon
        if color_type == 2:
            for j in range(0, stride, 3):
                rgba.extend((recon[j], recon[j + 1], recon[j + 2], 255))
        else:
            rgba.extend(recon)

    assert len(rgba) == width * height * 4
    return width, height, bytes(rgba)


def embed_icon(input_png: str, output_header: str) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(output_header)), exist_ok=True)
    with open(input_png, "rb") as f:
        png_bytes = f.read()

    width, height, data = _decode_png_rgba(png_bytes)
    compressed = zlib.compress(data, level=9)

    out = [
        "#pragma once\n",
        "#include <cstdint>\n\n",
        f"inline constexpr uint32_t kIconWidth = {width};\n",
        f"inline constexpr uint32_t kIconHeight = {height};\n",
        f"inline constexpr uint32_t kIconRawSize = {len(data)};\n",
        "inline constexpr uint8_t kIconCompressedData[] = {\n",
    ]
    chunk_size = 32
    for i in range(0, len(compressed), chunk_size):
        chunk = compressed[i : i + chunk_size]
        hex_str = ", ".join(f"0x{b:02x}" for b in chunk)
        out.append(f"    {hex_str},\n")
    out.append("};\n")

    with open(output_header, "w", encoding="utf-8") as f:
        f.writelines(out)

    print(f"Generated {output_header} ({len(compressed)} compressed / {len(data)} raw bytes)")


def embed_ico(input_png: str, output_ico: str) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(output_ico)), exist_ok=True)
    with open(input_png, "rb") as f:
        png_bytes = f.read()

    width, height, *_ = _parse_png_chunks(png_bytes)
    if not (1 <= width <= 256 and 1 <= height <= 256):
        sys.exit(f"PNG dimensions out of ICO range (1..256): {width}x{height}")

    icondir = struct.pack("<HHH", 0, 1, 1)
    icondirentry = struct.pack(
        "<BBBBHHII",
        0 if width == 256 else width,
        0 if height == 256 else height,
        0,
        0,
        1,
        32,
        len(png_bytes),
        22,
    )
    with open(output_ico, "wb") as f:
        f.write(icondir + icondirentry + png_bytes)

    print(f"Generated {output_ico} ({width}x{height}, {len(png_bytes)} PNG bytes)")


def embed_ffmpeg_bundle(lib_specs: list[str], output_cpp: str) -> None:
    if not lib_specs:
        sys.exit("Error: --libs requires at least one soname=filepath argument.")

    out = [
        '#include "Frontend/FFmpegEmbeddedTypes.h"\n',
        "#include <array>\n",
        "#include <cstdint>\n",
        "#include <span>\n\n",
    ]
    entries: list[tuple[int, str, int]] = []
    chunk_size = 16

    for idx, spec in enumerate(lib_specs):
        if "=" not in spec:
            sys.exit(f"Invalid --libs entry '{spec}', expected soname=filepath.")
        soname, filepath = spec.split("=", 1)
        if not soname or not filepath:
            sys.exit(f"Invalid --libs entry '{spec}', empty soname or filepath.")

        with open(filepath, "rb") as f:
            raw_data = f.read()
        compressed = zlib.compress(raw_data, level=6)
        entries.append((idx, soname, len(raw_data)))

        out.append(f"static const std::array<uint8_t, {len(compressed)}> kLibData_{idx} = {{\n")
        for i in range(0, len(compressed), chunk_size):
            chunk = compressed[i : i + chunk_size]
            hex_str = ", ".join(f"0x{b:02x}" for b in chunk)
            out.append(f"    {hex_str},\n")
        out.append("};\n\n")

    out.append(f"static const std::array<Frontend::EmbeddedFFmpeg::LibEntry, {len(entries)}> kEmbeddedLibs = {{{{\n")
    for idx, soname, raw_size in entries:
        out.append(f'    {{ "{soname}", kLibData_{idx}.data(), kLibData_{idx}.size(), {raw_size} }},\n')
    out.append("}};\n\n")
    out.append("namespace Frontend::EmbeddedFFmpeg {\n")
    out.append("std::span<const LibEntry> GetLibraries() noexcept {\n")
    out.append("    return kEmbeddedLibs;\n")
    out.append("}\n")
    out.append("}  // namespace Frontend::EmbeddedFFmpeg\n")

    os.makedirs(os.path.dirname(os.path.abspath(output_cpp)), exist_ok=True)
    with open(output_cpp, "w", encoding="utf-8") as f:
        f.writelines(out)

    print(f"Generated {output_cpp} with {len(entries)} embedded FFmpeg libraries.")


def _decode_imgui_base85(encoded: str) -> bytes:
    if len(encoded) % 5 != 0:
        sys.exit(f"Invalid ImGui Base85 length ({len(encoded)}), expected multiple of 5.")

    def decode_byte(ch: str) -> int:
        code = ord(ch)
        val = code - 36 if code >= ord("\\") else code - 35
        if not (0 <= val < 85):
            sys.exit(f"Invalid ImGui Base85 character: {ch!r}")
        return val

    decoded = bytearray((len(encoded) // 5) * 4)
    dst = 0
    for src in range(0, len(encoded), 5):
        tmp = (
            decode_byte(encoded[src])
            + 85
            * (
                decode_byte(encoded[src + 1])
                + 85
                * (
                    decode_byte(encoded[src + 2])
                    + 85 * (decode_byte(encoded[src + 3]) + 85 * decode_byte(encoded[src + 4]))
                )
            )
        )
        if tmp > 0xFFFFFFFF:
            sys.exit(f"ImGui Base85 uint32 overflow at offset {src}.")
        struct.pack_into("<I", decoded, dst, tmp)
        dst += 4
    return bytes(decoded)


def embed_cascadia(input_file: str, output_file: str) -> None:
    with open(input_file, "r", encoding="utf-8") as f:
        encoded = "".join(line.strip() for line in f)

    data = _decode_imgui_base85(encoded)

    chunk_size = 32
    out = [
        '#include "Frontend/GUI/Style/CascadiaMono.h"\n\n',
        "#include <cstdint>\n",
        "#include <span>\n\n",
        "static const uint8_t kCascadiaMonoCompressedTTF[] = {\n",
    ]
    for i in range(0, len(data), chunk_size):
        chunk = data[i : i + chunk_size]
        hex_str = ", ".join(f"0x{b:02x}" for b in chunk)
        out.append(f"    {hex_str},\n")
    out.append("};\n\n")
    out.append("std::span<const uint8_t> GetCascadiaMonoCompressedTTF() noexcept {\n")
    out.append("    return kCascadiaMonoCompressedTTF;\n")
    out.append("}\n")

    os.makedirs(os.path.dirname(os.path.abspath(output_file)), exist_ok=True)
    with open(output_file, "w", encoding="utf-8") as f:
        f.writelines(out)

    print(f"Generated {output_file} ({len(data)} decoded bytes from {len(encoded)} base85 chars)")


def embed_sid_wavetables(input_file: str, output_file: str) -> None:
    with open(input_file, "rb") as f:
        data = f.read()

    expected_bytes = 4 * 4096 * 2
    if len(data) != expected_bytes:
        sys.exit(f"Error: {input_file} size {len(data)} != expected {expected_bytes} bytes.")

    arrays = ["wave6581_PST", "wave6581_PS_", "wave6581_P_T", "wave6581__ST"]
    out = [
        '#include "Hardware/Audio/SIDWaveTables.h"\n\n',
        "namespace Hardware {\n\n",
    ]

    offset = 0
    chunk_size = 16
    for arr_name in arrays:
        values = struct.unpack_from("<4096H", data, offset)
        offset += 4096 * 2
        if any((v & 0x0F) != 0 for v in values):
            sys.exit(f"Error: {input_file} ({arr_name}) contains non-zero low nibble.")
        out.append(f"extern const uint8_t {arr_name}[4096] = {{\n")
        for i in range(0, len(values), chunk_size):
            chunk = values[i : i + chunk_size]
            hex_str = ", ".join(f"0x{v >> 4:02x}" for v in chunk)
            out.append(f"    {hex_str},\n")
        out.append("};\n\n")

    out.append("}  // namespace Hardware\n")

    os.makedirs(os.path.dirname(os.path.abspath(output_file)), exist_ok=True)
    with open(output_file, "w", encoding="utf-8") as f:
        f.writelines(out)

    print(f"Generated {output_file} (4 SID wave tables)")


def embed_metainfo(input_file: str, output_file: str, version_arg: str = "") -> None:
    with open(input_file, "r", encoding="utf-8") as f:
        xml = f.read()

    repo_dir = os.path.dirname(os.path.dirname(os.path.abspath(input_file)))

    def run_git(git_args: list[str]) -> str:
        try:
            res = subprocess.run(
                ["git", *git_args],
                cwd=repo_dir,
                capture_output=True,
                text=True,
                check=True,
            )
            return res.stdout.strip()
        except (OSError, subprocess.CalledProcessError):
            return ""

    tag = run_git(["describe", "--tags", "--abbrev=0"])
    if tag:
        release_date = run_git(["log", "-1", "--format=%cs", tag])
    else:
        tag = re.sub(r"-\d+-g[0-9a-fA-F]+(?:-dirty)?$", "", (version_arg or "").strip())
        tag = re.sub(r"-dirty$", "", tag)
        release_date = run_git(["log", "-1", "--format=%cs", "HEAD"])

    version = tag.lstrip("v")
    # Preserve committed <release/> on tarball builds without git metadata.
    if re.match(r"^\d+\.\d+(?:\.\d+)?$", version) and version != "0.0.0":
        if not release_date:
            date_match = re.search(r'date="(\d{4}-\d{2}-\d{2})"', xml)
            release_date = date_match.group(1) if date_match else datetime.date.today().isoformat()
        releases_block = f'  <releases>\n    <release version="{version}" date="{release_date}"/>\n  </releases>'
        xml = re.sub(
            r"[ \t]*<releases\b[^>]*>.*?</releases>|[ \t]*<releases\s*/>",
            releases_block,
            xml,
            count=1,
            flags=re.DOTALL,
        )

    os.makedirs(os.path.dirname(os.path.abspath(output_file)), exist_ok=True)
    with open(output_file, "w", encoding="utf-8") as f:
        f.write(xml)

    print(f"Generated {output_file}")


def main() -> None:
    parser = argparse.ArgumentParser(description="Embed build resources into C++ headers.")
    parser.add_argument("--mode", required=True, choices=["binary", "vfs", "shaders", "icon", "ico", "cascadia", "sid_wavetables", "metainfo", "ffmpeg_bundle"])
    parser.add_argument("--output", required=True, help="Output header path")
    parser.add_argument("--output-cpp", default=None, help="Output source path (binary / vfs modes)")
    parser.add_argument("--input", help="Input file path (binary / icon / ico modes)")
    parser.add_argument("--var", help="C++ variable name (binary mode)")
    parser.add_argument("--llvm-mos-root", default="", help="LLVM-MOS root directory (vfs mode)")
    parser.add_argument("--linker-dir", help="Linker directory (vfs mode)")
    parser.add_argument("--libs-dir", help="Libs directory (vfs mode)")
    parser.add_argument("--microdos-libs-dir", default=None, help="MicroDOS Libs directory (vfs mode)")
    parser.add_argument("--vert", help="Vertex shader path (shaders mode)")
    parser.add_argument("--frag", help="Fragment shader path (shaders mode)")
    parser.add_argument("--libs", nargs="+", help="soname=filepath entries (ffmpeg_bundle mode)")
    parser.add_argument("--version", default="", help="Git version string (metainfo mode)")

    args = parser.parse_args()

    if args.mode == "binary":
        output_cpp = args.output_cpp or (os.path.splitext(args.output)[0] + ".cpp")
        embed_binary(args.input, args.var, args.output, output_cpp)
    elif args.mode == "vfs":
        output_cpp = args.output_cpp or (os.path.splitext(args.output)[0] + ".cpp")
        embed_vfs(args.llvm_mos_root, args.linker_dir, args.libs_dir, args.output, output_cpp, args.microdos_libs_dir)
    elif args.mode == "shaders":
        embed_shaders(args.vert, args.frag, args.output)
    elif args.mode == "icon":
        embed_icon(args.input, args.output)
    elif args.mode == "ico":
        embed_ico(args.input, args.output)
    elif args.mode == "cascadia":
        embed_cascadia(args.input, args.output)
    elif args.mode == "sid_wavetables":
        embed_sid_wavetables(args.input, args.output)
    elif args.mode == "metainfo":
        embed_metainfo(args.input, args.output, args.version)
    elif args.mode == "ffmpeg_bundle":
        embed_ffmpeg_bundle(args.libs or [], args.output)


if __name__ == "__main__":
    main()
