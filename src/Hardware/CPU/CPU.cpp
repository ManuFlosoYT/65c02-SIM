#include "Hardware/CPU/CPU.h"
#include "Hardware/Core/ISerializable.h"

namespace Hardware {

bool CPU::SaveState(std::ostream& out) const {
    ISerializable::Serialize(out, PC);
    ISerializable::Serialize(out, SP);
    ISerializable::Serialize(out, A);
    ISerializable::Serialize(out, X);
    ISerializable::Serialize(out, Y);
    ISerializable::Serialize(out, GetStatus());
    ISerializable::Serialize(out, isInit);
    ISerializable::Serialize(out, waiting);
    ISerializable::Serialize(out, remainingCycles);
    ISerializable::Serialize(out, cycleAccurate);
    ISerializable::Serialize(out, cycleCount);
    return out.good();
}

bool CPU::LoadState(std::istream& inputStream) {
    ISerializable::Deserialize(inputStream, PC);
    ISerializable::Deserialize(inputStream, SP);
    ISerializable::Deserialize(inputStream, A);
    ISerializable::Deserialize(inputStream, X);
    ISerializable::Deserialize(inputStream, Y);

    Byte status = 0;
    ISerializable::Deserialize(inputStream, status);
    SetStatus(status);

    ISerializable::Deserialize(inputStream, isInit);
    ISerializable::Deserialize(inputStream, waiting);
    ISerializable::Deserialize(inputStream, remainingCycles);
    ISerializable::Deserialize(inputStream, cycleAccurate);
    ISerializable::Deserialize(inputStream, cycleCount);

    current_page_base = nullptr;
    pagePtrValid = false;

    return inputStream.good();
}

}  // namespace Hardware
