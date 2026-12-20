#include "Hardware/Audio/Oscillator.h"
#include "Hardware/Core/ISerializable.h"

#include <iostream>

namespace Hardware {

bool Oscillator::SaveState(std::ostream& out, uint64_t dormantElapsed) const {
    Hardware::ISerializable::Serialize(out, accumulator);
    Hardware::ISerializable::Serialize(out, frequency);
    Hardware::ISerializable::Serialize(out, pulseWidth);
    Hardware::ISerializable::Serialize(out, control);
    Hardware::ISerializable::Serialize(out, noiseShift);
    Hardware::ISerializable::Serialize(out, oscOutput);
    env.SaveState(out, dormantElapsed);
    return out.good();
}

bool Oscillator::LoadState(std::istream& inStream) {
    Hardware::ISerializable::Deserialize(inStream, accumulator);
    Hardware::ISerializable::Deserialize(inStream, frequency);
    Hardware::ISerializable::Deserialize(inStream, pulseWidth);
    Hardware::ISerializable::Deserialize(inStream, control);
    Hardware::ISerializable::Deserialize(inStream, noiseShift);
    Hardware::ISerializable::Deserialize(inStream, oscOutput);
    cachedNoiseOutput = ExtractNoiseOutput(noiseShift);
    env.LoadState(inStream);
    return inStream.good();
}

}  // namespace Hardware
