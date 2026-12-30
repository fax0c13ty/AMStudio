#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/vstspeaker.h>
#include <cstring>

// A local test bundle exercises the real VST3 loader without installed plug-ins.
namespace {
using namespace Steinberg;
using namespace Steinberg::Vst;
constexpr TUID GainId = {'A', 'M', 'S', 't', 'u', 'd', 'i', 'o', 'T', 'e', 's', 't', 'G', 'a', 'i', 'n'};

class Gain final : public IComponent, public IAudioProcessor {
    uint32 refs = 1;
    bool active = false, started = false;
public:
    tresult queryInterface(const TUID iid, void **object) override
    {
        if (!std::memcmp(iid, IAudioProcessor_iid, sizeof(TUID)))
            *object = static_cast<IAudioProcessor *>(this);
        else if (!std::memcmp(iid, IComponent_iid, sizeof(TUID)) || !std::memcmp(iid, FUnknown_iid, sizeof(TUID)))
            *object = static_cast<IComponent *>(this);
        else
            return kNoInterface;
        addRef();
        return kResultOk;
    }
    uint32 addRef() override { return ++refs; }
    uint32 release() override
    {
        if (--refs)
            return refs;
        delete this;
        return 0;
    }
    tresult initialize(FUnknown *host) override { return host ? kResultOk : kInvalidArgument; }
    tresult terminate() override { return kResultOk; }
    tresult getControllerClassId(TUID) override { return kNotImplemented; }
    tresult setIoMode(IoMode) override { return kNotImplemented; }
    int32 getBusCount(MediaType type, BusDirection) override { return type == kAudio; }
    tresult getBusInfo(MediaType type, BusDirection dir, int32 index, BusInfo &bus) override
    {
        if (type != kAudio || index != 0)
            return kInvalidArgument;
        bus.mediaType = type;
        bus.direction = dir;
        bus.channelCount = 2;
        bus.busType = kMain;
        return kResultOk;
    }
    tresult getRoutingInfo(RoutingInfo &, RoutingInfo &) override { return kNotImplemented; }
    tresult activateBus(MediaType, BusDirection, int32, TBool) override { return kResultOk; }
    tresult setActive(TBool enabled) override { active = enabled; return kResultOk; }
    tresult setState(IBStream *) override { return kNotImplemented; }
    tresult getState(IBStream *) override { return kNotImplemented; }
    tresult setBusArrangements(SpeakerArrangement *, int32, SpeakerArrangement *, int32) override
    {
        return kResultFalse;
    }
    tresult getBusArrangement(BusDirection, int32, SpeakerArrangement &layout) override
    {
        layout = SpeakerArr::kStereo;
        return kResultOk;
    }
    tresult canProcessSampleSize(int32 size) override { return size == kSample32 ? kResultOk : kResultFalse; }
    uint32 getLatencySamples() override { return 0; }
    uint32 getTailSamples() override { return 0; }
    tresult setupProcessing(ProcessSetup &setup) override
    {
        return setup.maxSamplesPerBlock == 512 && setup.sampleRate == 48000 ? kResultOk : kResultFalse;
    }
    tresult setProcessing(TBool enabled) override { started = enabled; return kResultOk; }
    tresult process(ProcessData &data) override
    {
        if (!active || !started || data.numInputs != 1 || data.numOutputs != 1 || data.numSamples > 512)
            return kResultFalse;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < data.numSamples; ++i)
                data.outputs[0].channelBuffers32[ch][i] = data.inputs[0].channelBuffers32[ch][i] * (ch ? .5f : .25f);
        return kResultOk;
    }
};

class Factory final : public IPluginFactory {
public:
    tresult queryInterface(const TUID, void **out) override { *out = nullptr; return kNoInterface; }
    uint32 addRef() override { return 1; }
    uint32 release() override { return 1; }
    tresult getFactoryInfo(PFactoryInfo *) override { return kNotImplemented; }
    int32 countClasses() override { return 1; }
    tresult getClassInfo(int32, PClassInfo *info) override
    {
        *info = PClassInfo(GainId, PClassInfo::kManyInstances, kVstAudioEffectClass, "TestGain");
        return kResultOk;
    }
    tresult createInstance(FIDString id, FIDString iid, void **out) override
    {
        if (std::memcmp(id, GainId, sizeof(TUID)) || std::memcmp(iid, IComponent_iid, sizeof(TUID)))
            return kNoInterface;
        *out = static_cast<IComponent *>(new Gain);
        return kResultOk;
    }
};
}

extern "C" bool bundleEntry(void *bundle) { return bundle != nullptr; }
extern "C" bool bundleExit() { return true; }
extern "C" Steinberg::IPluginFactory *GetPluginFactory()
{
    static Factory factory;
    return &factory;
}
