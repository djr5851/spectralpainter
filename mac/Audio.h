#import <AVFAudio/AVFAudio.h>
#include "Synth.h"
#include <memory>

struct Instrument {
    spectral::Painting painting;
    spectral::Synth synth{painting, 48000};
    std::atomic<bool> playing{false};
};

inline AVAudioEngine* makeEngine(std::shared_ptr<Instrument> instrument, NSError** error) {
    AVAudioEngine* engine = [AVAudioEngine new];
    AVAudioFormat* mono = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:48000 channels:1];
    AVAudioSourceNode* source = [[AVAudioSourceNode alloc]
        initWithFormat:mono
        renderBlock:^OSStatus(BOOL*, const AudioTimeStamp*, AVAudioFrameCount count,
                              AudioBufferList* buffers) {
            auto* out = static_cast<float*>(buffers->mBuffers[0].mData);
            instrument->synth.render(out, count, instrument->playing.load(std::memory_order_relaxed));
            return noErr;
        }];
    [engine attachNode:source];
#if __MAC_OS_X_VERSION_MAX_ALLOWED >= 270000
    if (@available(macOS 27.0, *)) {
        if (![engine connect:source to:engine.mainMixerNode format:mono error:error]) return nil;
    } else
#endif
    {
        (void)error;
        [engine connect:source to:engine.mainMixerNode format:mono];
    }
    return engine;
}
