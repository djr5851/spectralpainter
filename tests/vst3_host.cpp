// Load the actual bundle through the VST3 ABI without a DAW or audio device.
#include "Synth.h"
#include "../editor/ProjectState.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/common/memorystream.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>
#else
#include <windows.h>
#endif

using namespace Steinberg;
using namespace Steinberg::Vst;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); std::exit(1); } } while (0)

static void checkInstance(IPluginFactory& factory, IBStream& input, MemoryStream& output,
                          const spectral::Painting& expected) {
    PClassInfo info{};
    CHECK(factory.getClassInfo(0, &info) == kResultOk);
    IComponent* component = nullptr;
    CHECK(factory.createInstance(info.cid, IComponent::iid, (void**)&component) == kResultOk);
    CHECK(component->initialize(nullptr) == kResultOk);
    CHECK(component->getBusCount(kAudio, kInput) == 0);
    CHECK(component->getBusCount(kAudio, kOutput) == 1);
    CHECK(component->setState(&input) == kResultOk);
    CHECK(component->getState(&output) == kResultOk);

    IAudioProcessor* proc = nullptr;
    CHECK(component->queryInterface(IAudioProcessor::iid, (void**)&proc) == kResultOk);
    constexpr int frames = 1031;
    ProcessSetup setup{kRealtime, kSample32, frames, 48000};
    CHECK(proc->setupProcessing(setup) == kResultOk);
    CHECK(component->activateBus(kAudio, kOutput, 0, true) == kResultOk);
    CHECK(component->setActive(true) == kResultOk);
    CHECK(proc->setProcessing(true) == kResultOk);

    spectral::Synth reference(expected, setup.sampleRate);
    ProcessContext context{};
    context.sampleRate = setup.sampleRate;
    float left[frames]{}, right[frames]{}, mono[frames]{};
    float* channels[] = {left, right};
    AudioBusBuffers bus;
    bus.numChannels = 2;
    bus.channelBuffers32 = channels;
    ProcessData data;
    data.numSamples = frames;
    data.numOutputs = 1;
    data.outputs = &bus;
    data.processContext = &context;
    data.symbolicSampleSize = kSample32;
    bool heard = false;
    for (int block = 0; block < 193; ++block) {
        const bool playing = block < 190;
        context.state = playing ? ProcessContext::kPlaying : 0;
        bus.silenceFlags = 0;
        CHECK(proc->process(data) == kResultOk);
        reference.render(mono, frames, playing);
        for (int i = 0; i < frames; ++i) {
            CHECK(std::abs(left[i] - mono[i]) < 1e-5f && left[i] == right[i]);
            if (std::abs(left[i]) > 0.01f) heard = true;
            if (block > 190) CHECK(left[i] == 0);
        }
        context.projectTimeSamples += frames;
    }
    CHECK(heard);
    CHECK(proc->setProcessing(false) == kResultOk);
    CHECK(component->setActive(false) == kResultOk);
    proc->release();
    CHECK(component->terminate() == kResultOk);
    component->release();
}

int main(int argc, char** argv) {
    CHECK(argc == 2);
#ifdef __APPLE__
    auto url = CFURLCreateFromFileSystemRepresentation(nullptr, (const UInt8*)argv[1], std::strlen(argv[1]), true);
    auto module = CFBundleCreate(nullptr, url);
    CFRelease(url);
    CHECK(module && CFBundleLoadExecutable(module));
    auto entry = (bool (*)(CFBundleRef))CFBundleGetFunctionPointerForName(module, CFSTR("bundleEntry"));
    auto exitModule = (bool (*)())CFBundleGetFunctionPointerForName(module, CFSTR("bundleExit"));
    auto getFactory = (GetFactoryProc)CFBundleGetFunctionPointerForName(module, CFSTR("GetPluginFactory"));
    CHECK(entry && entry(module));
#else
    auto module = LoadLibraryA(argv[1]);
    CHECK(module);
    auto entry = (bool (*)())GetProcAddress(module, "InitDll");
    auto exitModule = (bool (*)())GetProcAddress(module, "ExitDll");
    auto getFactory = (GetFactoryProc)GetProcAddress(module, "GetPluginFactory");
    CHECK(entry && entry());
#endif
    CHECK(getFactory && exitModule);
    auto* factory = getFactory();
    CHECK(factory);

    auto painting = std::make_unique<spectral::Painting>();
    spectral::BrushSettings brush;
    brush.chord = true;
    brush.count = 5;
    CHECK(brush.edit(1, "3.125"));
    painting->beginStroke({0,110.5}, false, brush.current());
    painting->lineTo({1023,205.25});
    auto bytes = spectral::saveProject(*painting, brush);
    bytes.resize(bytes.size() + 4); // iPlug's VST3 bypass flag
    MemoryStream seed(bytes.data(), bytes.size()), saved, reopened;
    checkInstance(*factory, seed, saved, *painting);
    CHECK(saved.getSize() == static_cast<TSize>(bytes.size()));
    CHECK(std::memcmp(saved.getData(), bytes.data(), bytes.size()) == 0);
    CHECK(saved.seek(0, IBStream::kIBSeekSet, nullptr) == kResultOk);
    checkInstance(*factory, saved, reopened, *painting);
    CHECK(reopened.getSize() == saved.getSize());
    CHECK(std::memcmp(reopened.getData(), saved.getData(), bytes.size()) == 0);

    factory->release();
    CHECK(exitModule());
#ifdef __APPLE__
    CFRelease(module);
#else
    FreeLibrary(module);
#endif
}
