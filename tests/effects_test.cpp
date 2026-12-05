#include <pxs/faust/Effects.h>
#include <algorithm>
#include <cmath>

using namespace pxs::faust;

int main()
{
    Chain chain;
    for(const auto& model : models)
    {
        auto effect = Effect::create(model.key, 48000);
        if(!effect || effect->controls().empty())
            return 1;
        for(const auto& control : effect->controls())
        {
            if(control.name == "cutoff" && (control.unit != "Hz" || control.scale != ControlScale::Logarithmic))
                return 12;
            if(control.name == "rate_Hz" && (control.unit != "Hz" || control.scale != ControlScale::Linear))
                return 13;
        }
        chain.replace({effect});
        if(!chain.prepare(44100, 3))
            return 8;
        float audio[] = {.25f, -.5f, .125f, -.25f, .5f, .375f};
        chain.process(audio, 2, 3);
        if(!std::isfinite(audio[0]) || !std::isfinite(audio[1]))
            return 2;
        float peak = 0.f;
        for(float sample : audio)
            peak = std::max(peak, std::abs(sample));
        if(effect->takeOutputPeak() != peak || effect->takeOutputPeak() != 0.f)
            return 10;
        const auto response = effect->frequencyResponse(48000);
        if(model.plot != Plot::None && (response.size() != 160 || !std::isfinite(response[80])))
            return 3;
        if(model.key == "lowpass" && !(response.front() > -1. && response.back() < -20.))
            return 4;
        if(model.key == "highpass" && !(response.front() < -30. && response.back() > -1.))
            return 5;
        if(model.key == "bandpass" && !(response[90] > response.front() && response[90] > response.back()))
            return 6;
        if(model.key == "eq" && std::abs(response[80]) > .1)
            return 7;
    }
    auto width = Effect::create("width", 48000, 5);
    width->setValue(0, 0.f);
    chain.replace({width});
    float audio[] = {.25f, -.25f, 0.f, 0.f, .75f};
    chain.process(audio, 1, 5);
    if(audio[0] != 0.f || audio[1] != 0.f || audio[2] != 0.f || audio[3] != 0.f || audio[4] != .75f)
        return 9;
    if(width->takeOutputPeak() != .75f)
        return 11;
}
