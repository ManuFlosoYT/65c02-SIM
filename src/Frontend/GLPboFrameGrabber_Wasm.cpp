#include "Frontend/GLPboFrameGrabber.h"

GLPboFrameGrabber::~GLPboFrameGrabber() = default;

void GLPboFrameGrabber::SetupPBOs(std::array<uint32_t, 2>& /*pbos*/, int /*width*/, int /*height*/) {}
void GLPboFrameGrabber::Initialize(int /*rawW*/, int /*rawH*/, int /*processedW*/, int /*processedH*/, bool /*recordRaw*/, bool /*recordProcessed*/) {}
bool GLPboFrameGrabber::Capture(uint32_t /*texRaw*/, uint32_t /*texProcessed*/, int /*processedW*/, int /*processedH*/, VideoFrameData& /*outFrame*/) { return false; }
void GLPboFrameGrabber::Cleanup() {}
