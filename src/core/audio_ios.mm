// iOS 专属 Objective-C++ 编译单元:
// miniaudio 在 iOS 上使用 AVAudioSession 等 ObjC API(见 miniaudio.h 里
// #include <AVFoundation/AVFoundation.h> 与 [[AVAudioSession ...] 调用),
// 必须按 Objective-C++ 编译,否则 Foundation/AVFoundation 头解析失败。
// 直接把 audio.cpp 的实现原样拉进来(它里面定义了 MINIAUDIO_IMPLEMENTATION)。
#include "audio.cpp"
