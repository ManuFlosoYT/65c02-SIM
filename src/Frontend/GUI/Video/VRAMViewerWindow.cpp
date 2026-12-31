#include "Frontend/GUI/Video/VRAMViewerWindow.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

#include "Backend/IEmulatorBackend.h"
#include "Frontend/Control/CRTParams.h"
#include "Frontend/Control/EmulationState.h"
#include "Frontend/Control/GLRenderTargets.h"
#include "Frontend/FrontendConstants.h"
#include "Frontend/GUI/ImGuiHelpers.h"
#include "Frontend/GUI/Video/VideoReadback.h"
#include "Frontend/GUI/Video/VideoRenderSurface.h"
#include "Frontend/GUI/Video/VRAMBitmapCodec.h"
#include "Frontend/Platform/PlatformCapabilities.h"
#include "Frontend/Platform/PlatformFileTransfer.h"
#include "Hardware/Core/Bus.h"
#include "Hardware/Core/FileUtils.h"
#include "Hardware/Video/GPU.h"
#include "Hardware/Video/MicroDosGPU.h"

using namespace Control;
using namespace Core;
using namespace Hardware;

namespace GUI {

namespace {

Word GetVRAMBusAddress(const Backend::IEmulatorBackend* backend, int x, int y, bool& isMapped) {
    Word baseAddr = 0x2000;
    Word endAddr = 0x3FFF;
    isMapped = true;
    if (backend == nullptr) {
        return baseAddr;
    }

    for (const auto& reg : backend->GetMem().GetRegisteredDevices()) {
        if (reg.device == &backend->GetGPU() && !reg.isVirtual) {
            baseAddr = reg.startAddress;
            endAddr = reg.endAddress;
            isMapped = reg.enabled;
            break;
        }
    }

    const Word offset = static_cast<Word>((static_cast<Word>(y) << 7U) | static_cast<Word>(x));
    const Word fullAddr = baseAddr + offset;
    if (fullAddr > endAddr) {
        isMapped = false;
    }
    return fullAddr;
}

ImVec4 VRAMColorToRGBA(Byte val) {
    const auto rgb = VRAMBitmapCodec::Decode2BitColor(val);
    return {
        static_cast<float>(rgb.r) / 255.0F,
        static_cast<float>(rgb.g) / 255.0F,
        static_cast<float>(rgb.b) / 255.0F,
        1.0F,
    };
}

void LoadVRAMFromFile(const std::string& imgPath, Backend::IEmulatorBackend* backend, RenderState& render) {
    if (backend == nullptr) {
        return;
    }
    std::vector<uint8_t> buf;
    if (Hardware::FileUtils::ReadBinaryFile(imgPath, buf, false)) {
        backend->GetGPU().LoadVRAM(buf);
        render.vramNeedsRefresh = true;
    }
}

void DrawRasterBeamOverlay(const Backend::IEmulatorBackend* backend,
                           ImVec2 imgMin,
                           int scale,
                           float imgW,
                           float imgH,
                           float uiScale) {
    if (backend == nullptr) {
        return;
    }
    const GPU::BeamSnapshot beam = backend->GetGPU().GetBeamSnapshot();
    const uint32_t beamX = beam.pixelX;
    const uint32_t beamY = beam.pixelY;
    const bool isBlanking = beam.isBlanking;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const float scaleF = static_cast<float>(scale);

    if (beamX < GPU::VRAM_WIDTH && beamY < GPU::VRAM_HEIGHT) {
        const float px = imgMin.x + static_cast<float>(beamX) * scaleF;
        const float py = imgMin.y + static_cast<float>(beamY) * scaleF;

        drawList->AddLine(ImVec2(imgMin.x, py + scaleF * 0.5F),
                          ImVec2(imgMin.x + imgW, py + scaleF * 0.5F),
                          IM_COL32(0, 255, 180, 45), 1.0F);

        drawList->AddLine(ImVec2(imgMin.x, py + scaleF * 0.5F),
                          ImVec2(px, py + scaleF * 0.5F),
                          IM_COL32(50, 255, 160, 120), 1.5F);

        const ImVec2 beamCenter(px + scaleF * 0.5F, py + scaleF * 0.5F);
        drawList->AddCircleFilled(beamCenter, scaleF * 2.5F, IM_COL32(0, 230, 255, 45));
        drawList->AddCircleFilled(beamCenter, scaleF * 1.3F, IM_COL32(80, 255, 200, 110));

        drawList->AddRectFilled(ImVec2(px, py), ImVec2(px + scaleF, py + scaleF),
                                IM_COL32(255, 255, 255, 240));
        drawList->AddRect(ImVec2(px - 1.0F, py - 1.0F), ImVec2(px + scaleF + 1.0F, py + scaleF + 1.0F),
                          IM_COL32(0, 255, 255, 255), 0.0F, 0, 1.5F);
    } else if (beamY < GPU::VRAM_HEIGHT) {
        const float py = imgMin.y + static_cast<float>(beamY) * scaleF;
        const float hblankSpan = static_cast<float>(GPU::DISPLAY_WIDTH - GPU::VRAM_WIDTH);
        const float hblankProg = static_cast<float>(beamX - GPU::VRAM_WIDTH) / hblankSpan;
        const float retraceX = (imgMin.x + imgW) - (hblankProg * imgW);
        drawList->AddLine(ImVec2(imgMin.x + imgW, py + scaleF * 0.5F),
                          ImVec2(imgMin.x, py + scaleF * 1.5F),
                          IM_COL32(255, 170, 0, 60), 1.0F);
        drawList->AddCircleFilled(ImVec2(retraceX, py + scaleF * (0.5F + hblankProg)),
                                  3.0F, IM_COL32(255, 180, 40, 170));
    } else {
        const float vblankSpan = static_cast<float>(GPU::DISPLAY_HEIGHT - GPU::VRAM_HEIGHT);
        const float vblankProg = static_cast<float>(beamY - GPU::VRAM_HEIGHT) / vblankSpan;
        drawList->AddLine(ImVec2(imgMin.x + imgW, imgMin.y + imgH),
                          ImVec2(imgMin.x, imgMin.y),
                          IM_COL32(255, 70, 70, 60), 1.0F);
        drawList->AddCircleFilled(ImVec2((imgMin.x + imgW) - (vblankProg * imgW),
                                         (imgMin.y + imgH) - (vblankProg * imgH)),
                                  4.0F, IM_COL32(255, 90, 90, 180));
    }

    std::array<char, 64> hudText{};
    const char* status = isBlanking ? (beamY >= GPU::VRAM_HEIGHT ? "V-BLANK" : "H-BLANK") : "DRAWING";
    std::snprintf(hudText.data(), hudText.size(), "BEAM: (%u, %u) [%s]", beamX, beamY, status);

    const ImVec2 textPos(imgMin.x + (8.0F * uiScale), imgMin.y + (8.0F * uiScale));
    const ImVec2 textSize = ImGui::CalcTextSize(hudText.data());
    drawList->AddRectFilled(
        ImVec2(textPos.x - (4.0F * uiScale), textPos.y - (2.0F * uiScale)),
        ImVec2(textPos.x + textSize.x + (4.0F * uiScale), textPos.y + textSize.y + (2.0F * uiScale)),
        IM_COL32(10, 15, 25, 200), 3.0F * uiScale);
    const uint32_t textColor = isBlanking ? IM_COL32(255, 180, 50, 255) : IM_COL32(80, 255, 180, 255);
    drawList->AddText(textPos, textColor, hudText.data());
}

}  // namespace

void VRAMViewerPanel::ExportVRAMBMP(const VideoRenderSurface& surface) {
    auto captureBmp = [this, &surface]() -> std::vector<uint8_t> {
        std::vector<uint8_t> pixels;
        int capW = 0;
        int capH = 0;
        if (!VideoReadback::TryReadProcessedRGB(surface, pixels, capW, capH)) {
            capW = Hardware::GPU::VRAM_WIDTH;
            capH = Hardware::GPU::VRAM_HEIGHT;
            pixels.resize(static_cast<size_t>(capW) * static_cast<size_t>(capH) * 3U);
            if (latestBackend_ != nullptr) {
                VRAMBitmapCodec::ConvertVRAMToRGB(latestBackend_->GetGPU(), pixels);
            }
        }
        return VRAMBitmapCodec::EncodeRGB24ToBMP(capW, capH, pixels);
    };

    if (!Frontend::Platform::SupportsLocalFilesystem()) {
        if (latestBackend_ == nullptr) {
            return;
        }
        const std::vector<uint8_t> bmp = captureBmp();
        Frontend::Platform::DownloadBytes("vram_capture.bmp", bmp);
        return;
    }

    Frontend::Platform::FileDialogRequest req{
        .key = "SaveVRAMImageKey",
        .title = "Save VRAM Image",
        .nativeFilters = ".bmp",
        .webAccept = ".bmp",
        .defaultPath = ".",
        .defaultFileName = VRAMBitmapCodec::MakeCaptureFilenamePrefix(),
    };

    Frontend::Platform::SaveFile(req, [captureBmp](const std::string& imgPath) {
        const std::vector<uint8_t> bmp = captureBmp();
        if (!bmp.empty()) {
            (void)Hardware::FileUtils::WriteBinaryFile(imgPath, bmp);
        }
    });
}

void VRAMViewerPanel::DrawControls(Backend::IEmulatorBackend* backend,
                                   const ROMState& rom,
                                   const EmulationState& emulation,
                                   RenderState& render,
                                   VideoRenderSurface& surface) {
    WrappingRow row;
    const bool cartLoaded = backend != nullptr ? backend->GetCartridge().loaded : false;
    row.PlaceNext(CalcButtonWidth("Load Image"));
    ImGui::BeginDisabled(cartLoaded || rom.loaded);
    if (ImGui::Button("Load Image")) {
        Frontend::Platform::FileDialogRequest req{
            .key = "ChooseVRAMImageKey",
            .title = "Choose VRAM Image",
            .nativeFilters = ".bin",
            .webAccept = ".bin",
            .defaultPath = ".",
        };
        Frontend::Platform::OpenFile(req, [this, &render](const Frontend::Platform::PickedFile& picked) {
            if (latestBackend_ == nullptr) {
                return;
            }
            if (picked.isInMemory) {
                if (!picked.bytes.empty()) {
                    latestBackend_->GetGPU().LoadVRAM(picked.bytes);
                    render.vramNeedsRefresh = true;
                }
            } else {
                LoadVRAMFromFile(picked.pathOrName, latestBackend_, render);
            }
        });
    }
    ImGui::EndDisabled();
    ShowHoveredTooltip((cartLoaded || rom.loaded) ? "Eject cartridge/ROM first to load images to VRAM"
                                                  : "Load a binary image file directly into VRAM",
                       ImGuiHoveredFlags_AllowWhenDisabled);

    row.PlaceNext(CalcButtonWidth("Export VRAM"));
    if (ImGui::Button("Export VRAM")) {
        ExportVRAMBMP(surface);
    }
    ShowHoveredTooltip("Export current VRAM framebuffer to a BMP image file");

    if (emulation.vramPixelInspector && hasPixelSelection_ && selectedPixelX_ >= 0 &&
        selectedPixelX_ < GPU::VRAM_WIDTH && selectedPixelY_ >= 0 && selectedPixelY_ < GPU::VRAM_HEIGHT) {
        row.PlaceNext(CalcButtonWidth("Clear"));
        if (ImGui::Button("Clear")) {
            hasPixelSelection_ = false;
        }
        ShowHoveredTooltip("Clear selected pixel inspection");

        const Byte val = backend != nullptr
                             ? backend->GetGPU().AcquireLatestFrame()[static_cast<size_t>(selectedPixelY_)]
                                                                     [static_cast<size_t>(selectedPixelX_)]
                             : Byte{0};
        const ImVec4 col = VRAMColorToRGBA(val);

        bool isMapped = false;
        const Word busAddr = GetVRAMBusAddress(backend, selectedPixelX_, selectedPixelY_, isMapped);
        std::array<char, 48> addrBuf{};
        if (isMapped) {
            std::snprintf(addrBuf.data(), addrBuf.size(), "$%04X (%02d, %02d)", busAddr, selectedPixelX_,
                          selectedPixelY_);
        } else {
            std::snprintf(addrBuf.data(), addrBuf.size(), "$%04X (%02d, %02d) [Unmapped]", busAddr, selectedPixelX_,
                          selectedPixelY_);
        }

        const float sepStep = 1.0F + row.spacingX;
        const float addrWidth = ImGui::CalcTextSize(addrBuf.data()).x;
        if (row.currentX > 0.0F && (row.currentX + row.spacingX + sepStep + addrWidth) <= row.availWidth) {
            ImGui::SameLine();
            ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
            ImGui::SameLine();
            row.currentX += row.spacingX + sepStep + addrWidth;
        } else {
            row.currentX = addrWidth;
        }
        ImGui::TextUnformatted(addrBuf.data());

        std::array<char, 24> rgbBuf{};
        std::snprintf(rgbBuf.data(), rgbBuf.size(), "RGB: 0x%02X", static_cast<unsigned int>(val & 0x3FU));
        const float swatchSize = 14.0F * render.uiScale;
        const float rgbGroupWidth = ImGui::CalcTextSize(rgbBuf.data()).x + row.spacingX + swatchSize;
        if (row.currentX > 0.0F && (row.currentX + row.spacingX + sepStep + rgbGroupWidth) <= row.availWidth) {
            ImGui::SameLine();
            ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
            ImGui::SameLine();
            row.currentX += row.spacingX + sepStep + rgbGroupWidth;
        } else {
            row.currentX = rgbGroupWidth;
        }
        ImGui::TextUnformatted(rgbBuf.data());
        ImGui::SameLine();
        ImGui::ColorButton("##selected_color", col, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoInputs,
                           ImVec2(swatchSize, swatchSize));
    }

    ImGui::Separator();
}

void VRAMViewerPanel::UpdateVideoFrame(Backend::IEmulatorBackend* backend,
                                       const EmulationState& emulation,
                                       const CRTParams& crt,
                                       RenderState& render,
                                       VideoRenderSurface& surface) {
    latestBackend_ = backend;
    rasterBeamEnabled_ = crt.rasterBeam;
    anyCrtFilters_ = crt.HasActiveFilters();

    if (!emulation.gpuEnabled) {
        surface.ReleaseVRAMAndCRT();
        lastVramBackend_ = nullptr;
        lastVramVersion_ = 0;
        hasLastCrtParams_ = false;
        phosphorCooldownFrames_ = 0;
        return;
    }

    const bool needsInitialUpload = (surface.VramTexture() == 0U);
    surface.EnsureVRAMTexture(GPU::VRAM_WIDTH, GPU::VRAM_HEIGHT);
    if (std::exchange(render.crtNeedsReset, false)) {
        surface.ResetCRT();
        hasLastCrtParams_ = false;
        phosphorCooldownFrames_ = 0;
    }

    bool vramDirty = std::exchange(render.vramNeedsRefresh, false);
    if (backend != nullptr) {
        const uint32_t currentVersion = backend->GetGPU().GetVRAMVersion();
        if (needsInitialUpload || backend != lastVramBackend_ || currentVersion != lastVramVersion_) {
            vramDirty = true;
            lastVramBackend_ = backend;
            lastVramVersion_ = currentVersion;
        }
    } else {
        lastVramBackend_ = nullptr;
        lastVramVersion_ = 0;
    }

    if (vramDirty && backend != nullptr) {
        std::array<uint8_t, static_cast<size_t>(GPU::VRAM_HEIGHT) * static_cast<size_t>(GPU::VRAM_WIDTH) * 3U>
            pixels{};
        VRAMBitmapCodec::ConvertVRAMToRGB(backend->GetGPU(), pixels);
        surface.UploadVRAMRGB(GPU::VRAM_WIDTH, GPU::VRAM_HEIGHT, pixels);
    }

    if (anyCrtFilters_) {
        const bool recordingProcessed = emulation.isRecordingVideo &&
                                        emulation.recordingSettings.type == RecordingType::Video &&
                                        emulation.recordingSettings.recordProcessed;
        const int internalW = recordingProcessed
                                  ? Frontend::kMaxRecordingWidth
                                  : std::clamp(targetCrtW_, static_cast<int>(GPU::VRAM_WIDTH), Frontend::kMaxRecordingWidth);
        const int internalH = recordingProcessed
                                  ? Frontend::kMaxRecordingHeight
                                  : std::clamp(targetCrtH_, static_cast<int>(GPU::VRAM_HEIGHT), Frontend::kMaxRecordingHeight);
        const bool paramsChanged = !hasLastCrtParams_ || (crt != lastCrtParams_) ||
                                   (internalW != lastCrtW_) || (internalH != lastCrtH_);
        const bool timeDependent = crt.HasTimeDependentFilters();
        const bool continuousTimeFilter = timeDependent && (crt.interlacing || crt.humBar || crt.noise || crt.vsyncJitter);
        if (vramDirty || paramsChanged) {
            phosphorCooldownFrames_ = crt.phosphorDecay ? 32 : 0;
        }
        const bool phosphorActive = crt.phosphorDecay && phosphorCooldownFrames_ > 0;
        if (vramDirty || !surface.HasProcessedDisplay() || paramsChanged || continuousTimeFilter || phosphorActive) {
            surface.ApplyCRT(internalW, internalH, crt, render.crtTime);
            lastCrtParams_ = crt;
            hasLastCrtParams_ = true;
            lastCrtW_ = internalW;
            lastCrtH_ = internalH;
            if (!vramDirty && !paramsChanged && phosphorCooldownFrames_ > 0) {
                --phosphorCooldownFrames_;
            }
        }
    } else {
        surface.ReleaseCRT();
        hasLastCrtParams_ = false;
        phosphorCooldownFrames_ = 0;
        surface.SetDisplayAsRawVRAM(GPU::VRAM_WIDTH, GPU::VRAM_HEIGHT);
    }
}

void VRAMViewerPanel::Draw(Backend::IEmulatorBackend* backend,
                           const ROMState& rom,
                           const EmulationState& emulation,
                           RenderState& render,
                           VideoRenderSurface& surface,
                           const WindowSlot& slot) {
    latestBackend_ = backend;
    if (!emulation.gpuEnabled) {
        return;
    }

    ImGui::SetNextWindowPos(slot.pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(slot.size, ImGuiCond_Always);
    ImGui::Begin("VRAM Viewer", nullptr, slot.flags);

    DrawControls(backend, rom, emulation, render, surface);

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const int scaleX = static_cast<int>(avail.x / static_cast<float>(GPU::VRAM_WIDTH));
    const int scaleY = static_cast<int>(avail.y / static_cast<float>(GPU::VRAM_HEIGHT));
    const int scale = std::max(1, std::min(scaleX, scaleY));

    const auto imgW = static_cast<float>(GPU::VRAM_WIDTH * scale);
    const auto imgH = static_cast<float>(GPU::VRAM_HEIGHT * scale);
    const int crtScale = std::min(scale, Frontend::kMaxCrtScale);
    targetCrtW_ = static_cast<int>(GPU::VRAM_WIDTH) * crtScale;
    targetCrtH_ = static_cast<int>(GPU::VRAM_HEIGHT) * crtScale;
    const float offsetX = std::floor((avail.x - imgW) * 0.5F);
    const float offsetY = std::floor((avail.y - imgH) * 0.5F);
    if (offsetX > 0.0F) {
        ImGui::SetCursorPosX(std::floor(ImGui::GetCursorPosX() + offsetX));
    }
    if (offsetY > 0.0F) {
        ImGui::SetCursorPosY(std::floor(ImGui::GetCursorPosY() + offsetY));
    }

    const GLuint displayTex = surface.LastDisplayTex() != 0U ? surface.LastDisplayTex() : surface.VramTexture();

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    auto setNearest = ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest;
    auto resetState = ImGui::GetPlatformIO().DrawCallback_ResetRenderState;
    auto setLinear = ImGui::GetPlatformIO().DrawCallback_SetSamplerLinear;
    if (!anyCrtFilters_ && setNearest != nullptr) {
        drawList->AddCallback(setNearest, nullptr);
    }

    ImGui::Image(static_cast<ImTextureID>(displayTex), ImVec2(imgW, imgH));

    if (!anyCrtFilters_) {
        if (resetState != nullptr) {
            drawList->AddCallback(resetState, nullptr);
        } else if (setLinear != nullptr) {
            drawList->AddCallback(setLinear, nullptr);
        }
    }
    const ImVec2 imgMin = ImGui::GetItemRectMin();

    if (ImGui::IsItemHovered()) {
        const ImVec2 mousePos = ImGui::GetMousePos();
        const int hoveredX = std::clamp(static_cast<int>((mousePos.x - imgMin.x) / imgW * static_cast<float>(GPU::VRAM_WIDTH)),
                                        0, static_cast<int>(GPU::VRAM_WIDTH - 1));
        const int hoveredY = std::clamp(static_cast<int>((mousePos.y - imgMin.y) / imgH * static_cast<float>(GPU::VRAM_HEIGHT)),
                                        0, static_cast<int>(GPU::VRAM_HEIGHT - 1));

        Byte mouseButtons = 0U;
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            mouseButtons |= MicroDosGPU::MOUSE_BTN_LEFT;
        }
        if (ImGui::IsMouseDown(ImGuiMouseButton_Right)) {
            mouseButtons |= MicroDosGPU::MOUSE_BTN_RIGHT;
        }
        if (ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
            mouseButtons |= MicroDosGPU::MOUSE_BTN_MIDDLE;
        }
        if (backend != nullptr) {
            if (backend != lastMouseBackend_ || hoveredX != lastMouseX_ ||
                hoveredY != lastMouseY_ || mouseButtons != lastMouseButtons_) {
                backend->GetMicroDosGPU().UpdateHostMouse(static_cast<Byte>(hoveredX),
                                                          static_cast<Byte>(hoveredY), mouseButtons);
                lastMouseBackend_ = backend;
                lastMouseX_ = hoveredX;
                lastMouseY_ = hoveredY;
                lastMouseButtons_ = mouseButtons;
            }
        }

        if (emulation.vramPixelInspector) {
            if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
                selectedPixelX_ = hoveredX;
                selectedPixelY_ = hoveredY;
                hasPixelSelection_ = true;
            }
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                hasPixelSelection_ = false;
            }

            if (ImGui::BeginItemTooltip()) {
                const Byte val = backend != nullptr
                                     ? backend->GetGPU().AcquireLatestFrame()[static_cast<size_t>(hoveredY)]
                                                                             [static_cast<size_t>(hoveredX)]
                                     : Byte{0};
                const uint8_t r = (val >> 4U) & 0x03U;
                const uint8_t g = (val >> 2U) & 0x03U;
                const uint8_t b = val & 0x03U;
                const ImVec4 col = VRAMColorToRGBA(val);

                bool isMapped = false;
                const Word busAddr = GetVRAMBusAddress(backend, hoveredX, hoveredY, isMapped);

                ImGui::Text("Pixel: (%d, %d)", hoveredX, hoveredY);
                if (isMapped) {
                    ImGui::Text("Bus: $%04X", busAddr);
                } else {
                    ImGui::Text("Bus: $%04X (Unmapped)", busAddr);
                }
                ImGui::Text("Palette: 0x%02X (%u) [R:%u G:%u B:%u]", static_cast<unsigned int>(val & 0x3FU),
                            static_cast<unsigned int>(val & 0x3FU), r, g, b);
                ImGui::SameLine();
                ImGui::ColorButton("##hover_color", col, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoInputs,
                                   ImVec2(14.0F * render.uiScale, 14.0F * render.uiScale));
                ImGui::EndTooltip();
            }
        }
    }

    if (emulation.vramPixelInspector && hasPixelSelection_ && selectedPixelX_ >= 0 &&
        selectedPixelX_ < GPU::VRAM_WIDTH && selectedPixelY_ >= 0 && selectedPixelY_ < GPU::VRAM_HEIGHT) {
        const float scaleF = static_cast<float>(scale);
        const float px = imgMin.x + static_cast<float>(selectedPixelX_) * scaleF;
        const float py = imgMin.y + static_cast<float>(selectedPixelY_) * scaleF;
        ImDrawList* selDrawList = ImGui::GetWindowDrawList();
        selDrawList->AddRect(ImVec2(px, py), ImVec2(px + scaleF, py + scaleF),
                             IM_COL32(255, 255, 0, 255), 0.0F, 0, 1.5F);
    }

    if (rasterBeamEnabled_) {
        DrawRasterBeamOverlay(backend, imgMin, scale, imgW, imgH, render.uiScale);
    }

    ImGui::End();
}

}  // namespace GUI
