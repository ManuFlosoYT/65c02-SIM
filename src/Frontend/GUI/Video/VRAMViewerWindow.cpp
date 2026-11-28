#include "Frontend/GUI/Video/VRAMViewerWindow.h"
#include "Frontend/GUI/Video/VRAMImageIO.h"
#include <imgui_internal.h>
#include <bit>

#include "Frontend/GUI/CustomFileDialog.h"
#ifdef TARGET_WASM
#include "Frontend/web/WebFileUtils.h"
#include <fstream>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <vector>

using namespace Control;
using namespace Core;
using namespace Hardware;

namespace GUI {

namespace {

int selectedPixelX = -1;
int selectedPixelY = -1;
bool hasPixelSelection = false;

Word GetVRAMBusAddress(AppState& state, int x, int y, bool& isMapped) {
    Word baseAddr = 0x2000;
    Word endAddr = 0x3FFF;
    isMapped = true;
    if (!state.backend) {
        return baseAddr;
    }

    for (const auto& reg : state.backend->GetMem().GetRegisteredDevices()) {
        if (reg.device == &state.backend->GetGPU() && !reg.isVirtual) {
            baseAddr = reg.startAddress;
            endAddr = reg.endAddress;
            isMapped = reg.enabled;
            break;
        }
    }

    Word offset = static_cast<Word>((static_cast<Word>(y) << 7U) | static_cast<Word>(x));
    Word fullAddr = baseAddr + offset;
    if (fullAddr > endAddr) {
        isMapped = false;
    }
    return fullAddr;
}

ImVec4 VRAMColorToRGBA(Byte val) {
    float r = static_cast<float>((val >> 4) & 0x03) / 3.0F;
    float g = static_cast<float>((val >> 2) & 0x03) / 3.0F;
    float b = static_cast<float>(val & 0x03) / 3.0F;
    return {r, g, b, 1.0F};
}

}  // namespace

static void DrawVRAMControls(AppState& state) {
#ifdef TARGET_WASM
    bool cartLoaded = state.backend ? state.backend->GetCartridge().loaded : false;
    ImGui::BeginDisabled(cartLoaded || state.rom.loaded);
    if (ImGui::Button("Load Image")) {
        WebFileUtils::onFilePickedCallback = [&state](const char* filename, const uint8_t* data, int size) {
            std::string virtualPath = "/tmp/" + std::string(filename);
            FILE* f = fopen(virtualPath.c_str(), "wb");
            if (f) {
                fwrite(data, 1, size, f);
                fclose(f);
            }
            VRAMImageIO::LoadVRAMFromFile(virtualPath, state);
        };
        WebFileUtils::open_browser_file_picker(".bin");
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        if (cartLoaded || state.rom.loaded) {
            ImGui::TextUnformatted("Eject cartridge/ROM first to load images to VRAM");
        } else {
            ImGui::TextUnformatted("Load a binary image file directly into VRAM");
        }
        ImGui::EndTooltip();
    }

    ImGui::SameLine();
    if (ImGui::Button("Export VRAM")) {
        VRAMImageIO::ExportVRAMBMP(state);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("Export current VRAM framebuffer to a BMP image file");
        ImGui::EndTooltip();
    }
#else
    bool cartLoaded = state.backend ? state.backend->GetCartridge().loaded : false;
    ImGui::BeginDisabled(cartLoaded || state.rom.loaded);
    if (ImGui::Button("Load Image")) {
        if (!Frontend::CustomFileDialog::IsOpened()) {
            Frontend::CustomFileDialog::OpenDialog("ChooseVRAMImageKey", "Choose VRAM Image", ".bin", ".", "");
        }
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::BeginTooltip();
        if (cartLoaded || state.rom.loaded) {
            ImGui::TextUnformatted("Eject cartridge/ROM first to load images to VRAM");
        } else {
            ImGui::TextUnformatted("Load a binary image file directly into VRAM");
        }
        ImGui::EndTooltip();
    }

    ImGui::SameLine();
    if (ImGui::Button("Export VRAM")) {
        VRAMImageIO::ExportVRAMBMP(state);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::TextUnformatted("Export current VRAM framebuffer to a BMP image file");
        ImGui::EndTooltip();
    }
#endif

    if (state.emulation.vramPixelInspector && hasPixelSelection && selectedPixelX >= 0 && selectedPixelX < GPU::VRAM_WIDTH && selectedPixelY >= 0 &&
        selectedPixelY < GPU::VRAM_HEIGHT) {
        ImGui::SameLine();
        if (ImGui::Button("Clear")) {
            hasPixelSelection = false;
        }
        if (ImGui::IsItemHovered()) {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted("Clear selected pixel inspection");
            ImGui::EndTooltip();
        }

        ImGui::SameLine();
        ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);

        Byte val = state.backend
                       ? state.backend->GetGPU().AcquireLatestFrame()[static_cast<size_t>(selectedPixelY)]
                                                                     [static_cast<size_t>(selectedPixelX)]
                       : Byte{0};
        ImVec4 col = VRAMColorToRGBA(val);

        bool isMapped = false;
        Word busAddr = GetVRAMBusAddress(state, selectedPixelX, selectedPixelY, isMapped);

        ImGui::SameLine();
        if (isMapped) {
            ImGui::Text("$%04X (%02d, %02d)", busAddr, selectedPixelX, selectedPixelY);
        } else {
            ImGui::Text("$%04X (%02d, %02d) [Unmapped]", busAddr, selectedPixelX, selectedPixelY);
        }

        ImGui::SameLine();
        ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);

        ImGui::SameLine();
        ImGui::Text("RGB: 0x%02X", static_cast<unsigned int>(val & 0x3FU));
        ImGui::SameLine();
        ImGui::ColorButton("##selected_color", col, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoInputs,
                           ImVec2(14, 14));
    }

    ImGui::Separator();
}

void ForceRefreshVRAM(AppState& state) {
    if (!state.backend) {
        return;
    }
    GPU& gpu = state.backend->GetGPU();
    std::array<unsigned char, static_cast<size_t>(GPU::VRAM_HEIGHT) * static_cast<size_t>(GPU::VRAM_WIDTH) * 3>
        pixels;
    VRAMImageIO::ConvertVRAMToRGB(gpu, pixels.data());
    glBindTexture(GL_TEXTURE_2D, state.render.vramTexture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GPU::VRAM_WIDTH, GPU::VRAM_HEIGHT, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

static void DrawRasterBeamOverlay(AppState& state, ImVec2 imgMin, int scale, float imgW, float imgH) {
    if (!state.backend) {
        return;
    }
    const GPU::BeamSnapshot beam = state.backend->GetGPU().GetBeamSnapshot();
    const uint32_t beamX = beam.pixelX;
    const uint32_t beamY = beam.pixelY;
    const bool isBlanking = beam.isBlanking;

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    float scaleF = static_cast<float>(scale);

    if (beamX < GPU::VRAM_WIDTH && beamY < GPU::VRAM_HEIGHT) {
        float px = imgMin.x + static_cast<float>(beamX) * scaleF;
        float py = imgMin.y + static_cast<float>(beamY) * scaleF;

        drawList->AddLine(ImVec2(imgMin.x, py + scaleF * 0.5F),
                          ImVec2(imgMin.x + imgW, py + scaleF * 0.5F),
                          IM_COL32(0, 255, 180, 45), 1.0F);

        drawList->AddLine(ImVec2(imgMin.x, py + scaleF * 0.5F),
                          ImVec2(px, py + scaleF * 0.5F),
                          IM_COL32(50, 255, 160, 120), 1.5F);

        ImVec2 beamCenter(px + scaleF * 0.5F, py + scaleF * 0.5F);
        drawList->AddCircleFilled(beamCenter, scaleF * 2.5F, IM_COL32(0, 230, 255, 45));
        drawList->AddCircleFilled(beamCenter, scaleF * 1.3F, IM_COL32(80, 255, 200, 110));

        drawList->AddRectFilled(ImVec2(px, py), ImVec2(px + scaleF, py + scaleF),
                                IM_COL32(255, 255, 255, 240));
        drawList->AddRect(ImVec2(px - 1.0F, py - 1.0F), ImVec2(px + scaleF + 1.0F, py + scaleF + 1.0F),
                          IM_COL32(0, 255, 255, 255), 0.0F, 0, 1.5F);
    } else if (beamY < GPU::VRAM_HEIGHT) {
        float py = imgMin.y + static_cast<float>(beamY) * scaleF;
        float hblankSpan = static_cast<float>(GPU::DISPLAY_WIDTH - GPU::VRAM_WIDTH);
        float hblankProg = static_cast<float>(beamX - GPU::VRAM_WIDTH) / hblankSpan;
        float retraceX = (imgMin.x + imgW) - (hblankProg * imgW);
        drawList->AddLine(ImVec2(imgMin.x + imgW, py + scaleF * 0.5F),
                          ImVec2(imgMin.x, py + scaleF * 1.5F),
                          IM_COL32(255, 170, 0, 60), 1.0F);
        drawList->AddCircleFilled(ImVec2(retraceX, py + scaleF * (0.5F + hblankProg)),
                                  3.0F, IM_COL32(255, 180, 40, 170));
    } else {
        float vblankSpan = static_cast<float>(GPU::DISPLAY_HEIGHT - GPU::VRAM_HEIGHT);
        float vblankProg = static_cast<float>(beamY - GPU::VRAM_HEIGHT) / vblankSpan;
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

    ImVec2 textPos(imgMin.x + 8.0F, imgMin.y + 8.0F);
    ImVec2 textSize = ImGui::CalcTextSize(hudText.data());
    drawList->AddRectFilled(ImVec2(textPos.x - 4.0F, textPos.y - 2.0F),
                            ImVec2(textPos.x + textSize.x + 4.0F, textPos.y + textSize.y + 2.0F),
                            IM_COL32(10, 15, 25, 200), 3.0F);
    uint32_t textColor = isBlanking ? IM_COL32(255, 180, 50, 255) : IM_COL32(80, 255, 180, 255);
    drawList->AddText(textPos, textColor, hudText.data());
}

static void EnsureGPUResources(AppState& state) {
    if (state.render.vramTexture == 0) {
        glGenTextures(1, &state.render.vramTexture);
        glBindTexture(GL_TEXTURE_2D, state.render.vramTexture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        std::array<unsigned char, static_cast<std::size_t>(GPU::VRAM_HEIGHT) * GPU::VRAM_WIDTH * 3> emptyPixels{};
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, GPU::VRAM_WIDTH, GPU::VRAM_HEIGHT, 0, GL_RGB, GL_UNSIGNED_BYTE,
                     emptyPixels.data());
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    if (!state.crtFilter.IsInitialized()) {
        state.crtFilter.Init(1440, 1080);
    }
}

static void ReleaseGPUResources(AppState& state) {
    if (state.render.vramTexture != 0) {
        glDeleteTextures(1, &state.render.vramTexture);
        state.render.vramTexture = 0;
    }
    if (state.crtFilter.IsInitialized()) {
        state.crtFilter.Destroy();
    }
    state.render.lastDisplayTex = 0;
}

void DrawVRAMViewerWindow(AppState& state, ImVec2 work_pos, ImVec2 work_size, float top_section_height,
                          ImGuiWindowFlags window_flags) {
    if (!state.emulation.gpuEnabled) {
        ReleaseGPUResources(state);
        return;
    }
    const bool needsInitialUpload = (state.render.vramTexture == 0);
    EnsureGPUResources(state);

    float leftWidth = work_size.x * 0.5F;
    float rightWidth = work_size.x - leftWidth;
    float bottomSectionHeight = work_size.y - top_section_height;

    ImGui::SetNextWindowPos(ImVec2(work_pos.x + leftWidth, work_pos.y + top_section_height), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(rightWidth, bottomSectionHeight), ImGuiCond_Always);
    ImGui::Begin("VRAM Viewer", nullptr, window_flags);

    DrawVRAMControls(state);
    static const Backend::IEmulatorBackend* lastVramBackend = nullptr;
    static uint32_t lastVramVersion = 0;
    bool vramDirty = false;
    if (state.backend) {
        const uint32_t currentVersion = state.backend->GetGPU().GetVRAMVersion();
        if (needsInitialUpload || state.backend.get() != lastVramBackend || currentVersion != lastVramVersion) {
            vramDirty = true;
            lastVramBackend = state.backend.get();
            lastVramVersion = currentVersion;
        }
    } else {
        lastVramBackend = nullptr;
        lastVramVersion = 0;
    }
    if (vramDirty) {
        ForceRefreshVRAM(state);
    }

        ImVec2 avail = ImGui::GetContentRegionAvail();
        int scaleX = static_cast<int>(avail.x / static_cast<float>(GPU::VRAM_WIDTH));
        int scaleY = static_cast<int>(avail.y / static_cast<float>(GPU::VRAM_HEIGHT));
        int scale = std::max(1, std::min(scaleX, scaleY));

        const auto imgW = static_cast<float>(GPU::VRAM_WIDTH * scale);
        const auto imgH = static_cast<float>(GPU::VRAM_HEIGHT * scale);
        float offsetX = std::floor((avail.x - imgW) * 0.5F);
        float offsetY = std::floor((avail.y - imgH) * 0.5F);
        if (offsetX > 0.0F) {
            ImGui::SetCursorPosX(std::floor(ImGui::GetCursorPosX() + offsetX));
        }
        if (offsetY > 0.0F) {
            ImGui::SetCursorPosY(std::floor(ImGui::GetCursorPosY() + offsetY));
        }

        bool anyCRT = state.crt.HasActiveFilters();

        GLuint displayTex = state.render.vramTexture;
        if (anyCRT) {
            const int internalH = 1080;
            const int internalW = 1440;
            bool isEmulating = state.backend && (!state.backend->IsPaused() && state.backend->IsRunning());
            if (vramDirty || state.render.lastDisplayTex == 0 || isEmulating) {
                GUI::CRTParams params;
                params.scanlines = state.crt.scanlines;
                params.interlacing = state.crt.interlacing;
                params.curvature = state.crt.curvature;
                params.chromatic = state.crt.chromatic;
                params.blur = state.crt.blur;
                params.shadowMask = state.crt.shadowMask;
                params.vignette = state.crt.vignette;
                params.cornerRounding = state.crt.cornerRounding;
                params.glassGlare = state.crt.glassGlare;
                params.colorBleeding = state.crt.colorBleeding;
                params.noise = state.crt.noise;
                params.vsyncJitter = state.crt.vsyncJitter;
                params.phosphorDecay = state.crt.phosphorDecay;
                params.bloom = state.crt.bloom;
                params.ghosting = state.crt.ghosting;
                params.halation = state.crt.halation;
                params.moire = state.crt.moire;
                params.gamma = state.crt.gamma;
                params.sharpPixels = state.crt.sharpPixels;
                params.humBar = state.crt.humBar;
                params.monitorType = state.crt.monitorType;
                params.time = state.crt.time;

                displayTex = state.crtFilter.Apply(state.render.vramTexture, internalW, internalH, params);
                state.render.lastDisplayTex = displayTex;
                state.render.lastDisplayW = internalW;
                state.render.lastDisplayH = internalH;
            } else {
                displayTex = state.render.lastDisplayTex;
            }
        } else {
            state.render.lastDisplayTex = state.render.vramTexture;
            state.render.lastDisplayW = GPU::VRAM_WIDTH;
            state.render.lastDisplayH = GPU::VRAM_HEIGHT;
        }

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        auto setNearest = ImGui::GetPlatformIO().DrawCallback_SetSamplerNearest;
        auto resetState = ImGui::GetPlatformIO().DrawCallback_ResetRenderState;
        auto setLinear = ImGui::GetPlatformIO().DrawCallback_SetSamplerLinear;
        if (!anyCRT && setNearest != nullptr) {
            drawList->AddCallback(setNearest, nullptr);
        }

        ImGui::Image((ImTextureID)(intptr_t)displayTex, ImVec2(imgW, imgH));

        if (!anyCRT) {
            if (resetState != nullptr) {
                drawList->AddCallback(resetState, nullptr);
            } else if (setLinear != nullptr) {
                drawList->AddCallback(setLinear, nullptr);
            }
        }
        ImVec2 imgMin = ImGui::GetItemRectMin();

        if (ImGui::IsItemHovered()) {
            ImVec2 mousePos = ImGui::GetMousePos();
            int hoveredX = std::clamp(static_cast<int>((mousePos.x - imgMin.x) / imgW * static_cast<float>(GPU::VRAM_WIDTH)),
                                      0, static_cast<int>(GPU::VRAM_WIDTH - 1));
            int hoveredY = std::clamp(static_cast<int>((mousePos.y - imgMin.y) / imgH * static_cast<float>(GPU::VRAM_HEIGHT)),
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
            if (state.backend) {
                static const Backend::IEmulatorBackend* lastMouseBackend = nullptr;
                static int lastMouseX = -1;
                static int lastMouseY = -1;
                static Byte lastMouseButtons = 0xFFU;
                if (state.backend.get() != lastMouseBackend || hoveredX != lastMouseX ||
                    hoveredY != lastMouseY || mouseButtons != lastMouseButtons) {
                    state.backend->GetMicroDosGPU().UpdateHostMouse(static_cast<Byte>(hoveredX),
                                                                    static_cast<Byte>(hoveredY), mouseButtons);
                    lastMouseBackend = state.backend.get();
                    lastMouseX = hoveredX;
                    lastMouseY = hoveredY;
                    lastMouseButtons = mouseButtons;
                }
            }

            if (state.emulation.vramPixelInspector) {
                if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
                    selectedPixelX = hoveredX;
                    selectedPixelY = hoveredY;
                    hasPixelSelection = true;
                }
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
                    hasPixelSelection = false;
                }

                if (ImGui::BeginItemTooltip()) {
                    Byte val = state.backend
                                   ? state.backend->GetGPU().AcquireLatestFrame()[static_cast<size_t>(hoveredY)]
                                                                                 [static_cast<size_t>(hoveredX)]
                                   : Byte{0};
                    uint8_t r = (val >> 4) & 0x03;
                    uint8_t g = (val >> 2) & 0x03;
                    uint8_t b = val & 0x03;
                    ImVec4 col = VRAMColorToRGBA(val);

                    bool isMapped = false;
                    Word busAddr = GetVRAMBusAddress(state, hoveredX, hoveredY, isMapped);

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
                                       ImVec2(14, 14));
                    ImGui::EndTooltip();
                }
            }
        }

        if (state.emulation.vramPixelInspector && hasPixelSelection && selectedPixelX >= 0 && selectedPixelX < GPU::VRAM_WIDTH && selectedPixelY >= 0 &&
            selectedPixelY < GPU::VRAM_HEIGHT) {
            float scaleF = static_cast<float>(scale);
            float px = imgMin.x + static_cast<float>(selectedPixelX) * scaleF;
            float py = imgMin.y + static_cast<float>(selectedPixelY) * scaleF;
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            drawList->AddRect(ImVec2(px, py), ImVec2(px + scaleF, py + scaleF),
                              IM_COL32(255, 255, 0, 255), 0.0F, 0, 1.5F);
        }

        if (state.crt.rasterBeam) {
            DrawRasterBeamOverlay(state, imgMin, scale, imgW, imgH);
        }

        ImGui::End();

#ifndef TARGET_WASM
    VRAMImageIO::HandleVRAMLoadDialog(state);
    VRAMImageIO::HandleVRAMSaveDialog(state);
#endif
}

}  // namespace GUI
