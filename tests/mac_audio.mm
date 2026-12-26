#import "Audio.h"
#include <cmath>
#include <cstdio>

// Exercise the same source node and mixer as the standalone app without
// sending anything to the output device.
int main() {
    @autoreleasepool {
        auto instrument = std::make_shared<Instrument>();
        instrument->painting.beginStroke({0,144});
        instrument->painting.lineTo({200,144});
        instrument->playing = true;
        NSError* error = nil;
        AVAudioEngine* engine = makeEngine(instrument, &error);
        AVAudioFormat* stereo = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:44100 channels:2];
        if (!engine || ![engine enableManualRenderingMode:AVAudioEngineManualRenderingModeOffline
            format:stereo maximumFrameCount:512 error:&error] || ![engine startAndReturnError:&error]) {
            NSLog(@"Audio setup failed: %@", error);
            return 1;
        }
        AVAudioPCMBuffer* buffer = [[AVAudioPCMBuffer alloc] initWithPCMFormat:stereo frameCapacity:512];
        for (int block = 0; block < 16; ++block) {
            if (block == 8) instrument->playing = false;
            if ([engine renderOffline:512 toBuffer:buffer error:&error] != AVAudioEngineManualRenderingStatusSuccess) {
                NSLog(@"Render failed: %@", error);
                return 1;
            }
            if (buffer.frameLength != 512) return 1;
            for (int channel = 0; channel < 2; ++channel) {
                double power = 0;
                for (int i = 0; i < 512; ++i) {
                    float v = buffer.floatChannelData[channel][i];
                    power += v * v;
                }
                if (!std::isfinite(power) || (block == 7 && power < 0.01) ||
                    (block == 15 && power > 1e-8)) {
                    std::fprintf(stderr, "Unexpected power %g in block %d channel %d\n", power, block, channel);
                    return 1;
                }
            }
        }
        [engine stop];
    }
}
