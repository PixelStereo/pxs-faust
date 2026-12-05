#include <pxs/faust/Effects.h>

#include "faust/dsp/dsp.h"
#include "faust/gui/UI.h"
#include "faust/gui/meta.h"
#include "generated/NyxFxBandPass.h"
#include "generated/NyxFxChorus.h"
#include "generated/NyxFxCompressor.h"
#include "generated/NyxFxDelay.h"
#include "generated/NyxFxDistortion.h"
#include "generated/NyxFxEqualizer.h"
#include "generated/NyxFxFlanger.h"
#include "generated/NyxFxHighPass.h"
#include "generated/NyxFxLowPass.h"
#include "generated/NyxFxNoiseGate.h"
#include "generated/NyxFxReverb.h"
#include "generated/NyxFxStereoWidth.h"
#include "generated/NyxFxTremolo.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <unordered_map>

namespace pxs::faust
{
const std::array<Model, 13> models{{
    {"lowpass", "Low-pass filter", 1.f, Plot::Resonant},
    {"highpass", "High-pass filter", 1.f, Plot::Resonant},
    {"bandpass", "Band-pass filter", 1.f, Plot::Resonant},
    {"eq", "3-band EQ", 1.f, Plot::Equalizer},
    {"delay", "Delay", .35f},
    {"reverb", "Freeverb", .35f},
    {"distortion", "Distortion", 1.f},
    {"compressor", "Compressor", 1.f},
    {"gate", "Noise gate", 1.f},
    {"chorus", "Chorus", .5f},
    {"flanger", "Flanger", .5f},
    {"tremolo", "Tremolo", 1.f},
    {"width", "Stereo width", 1.f},
}};

namespace
{
template <typename Dsp>
std::unique_ptr<dsp> makeProcessor()
{
  return std::make_unique<Dsp>();
}

constexpr std::array memoryPerPair{
    sizeof(NyxFxLowPass), sizeof(NyxFxHighPass), sizeof(NyxFxBandPass), sizeof(NyxFxEqualizer),
    sizeof(NyxFxDelay), sizeof(NyxFxReverb), sizeof(NyxFxDistortion), sizeof(NyxFxCompressor),
    sizeof(NyxFxNoiseGate), sizeof(NyxFxChorus), sizeof(NyxFxFlanger), sizeof(NyxFxTremolo),
    sizeof(NyxFxStereoWidth),
};

constexpr std::array factories{
    &makeProcessor<NyxFxLowPass>, &makeProcessor<NyxFxHighPass>, &makeProcessor<NyxFxBandPass>,
    &makeProcessor<NyxFxEqualizer>, &makeProcessor<NyxFxDelay>, &makeProcessor<NyxFxReverb>,
    &makeProcessor<NyxFxDistortion>, &makeProcessor<NyxFxCompressor>, &makeProcessor<NyxFxNoiseGate>,
    &makeProcessor<NyxFxChorus>, &makeProcessor<NyxFxFlanger>, &makeProcessor<NyxFxTremolo>,
    &makeProcessor<NyxFxStereoWidth>,
};

float finiteSample(float sample)
{
  return std::isfinite(sample) ? sample : 0.f;
}
}

struct Effect::Backend final : UI
{
  explicit Backend(Effect& owner, bool discover) : effect(owner), discover(discover) {}
  Effect& effect;
  std::unique_ptr<dsp> processor;
  std::array<float*, 128> zones{};
  std::size_t next{};
  bool discover;
  float blend{};
  struct Presentation
  {
    std::string_view unit;
    ControlScale scale{ControlScale::Linear};
  };
  std::unordered_map<float*, Presentation> presentation;

  void declare(float* zone, const char* key, const char* value) override
  {
    if(!discover || !zone)
      return;
    if(std::string_view(key) == "unit")
      presentation[zone].unit = value;
    else if(std::string_view(key) == "scale" && std::string_view(value) == "log")
      presentation[zone].scale = ControlScale::Logarithmic;
  }

  void add(const char* label, float* zone, float initial, float low, float high, float step)
  {
    const auto index = next++;
    if(index >= zones.size())
      return;
    if(discover)
    {
      const auto metadata = presentation.find(zone);
      const Presentation ui = metadata == presentation.end() ? Presentation{} : metadata->second;
      effect.m_controls.push_back({label, low, high, initial, step, ui.unit, ui.scale});
      effect.m_values[index].store(initial, std::memory_order_relaxed);
    }
    zones[index] = zone;
  }
  void openTabBox(const char*) override {}
  void openHorizontalBox(const char*) override {}
  void openVerticalBox(const char*) override {}
  void closeBox() override {}
  void addButton(const char* l, float* z) override { add(l, z, 0, 0, 1, 1); }
  void addCheckButton(const char* l, float* z) override { add(l, z, 0, 0, 1, 1); }
  void addVerticalSlider(const char* l, float* z, float v, float lo, float hi, float step) override
  {
    add(l, z, v, lo, hi, step);
  }
  void addHorizontalSlider(const char* l, float* z, float v, float lo, float hi, float step) override
  {
    add(l, z, v, lo, hi, step);
  }
  void addNumEntry(const char* l, float* z, float v, float lo, float hi, float step) override
  {
    add(l, z, v, lo, hi, step);
  }
  void addHorizontalBargraph(const char*, float*, float, float) override {}
  void addVerticalBargraph(const char*, float*, float, float) override {}
  void addSoundfile(const char*, const char*, Soundfile**) override {}
};

Effect::Effect(const Model& model)
    : m_model(model), m_wet(model.wet)
{
}

Effect::~Effect() = default;

std::size_t Effect::memoryFor(std::string_view key, int channels)
{
  const auto model = std::find_if(models.begin(), models.end(), [key](const auto& m) { return m.key == key; });
  return model == models.end() ? 0
      : (memoryPerPair[std::size_t(model - models.begin())] + sizeof(Backend))
          * std::size_t(std::max(1, (channels + 1) / 2));
}

std::shared_ptr<Effect> Effect::create(std::string_view key, int sampleRate, int channels)
{
  const auto model = std::find_if(models.begin(), models.end(), [key](const auto& m) { return m.key == key; });
  if(model == models.end() || memoryFor(key, channels) > Chain::memoryBudget)
    return {};
  auto effect = std::shared_ptr<Effect>(new Effect(*model));
  effect->prepare(sampleRate, channels);
  return effect;
}

void Effect::prepare(int sampleRate, int channels)
{
  m_output_peak.store(0.f, std::memory_order_relaxed);
  const int rate = std::clamp(sampleRate, 8000, 192000);
  const auto factory = factories[std::size_t(&m_model - models.data())];
  const auto pairCount = std::size_t(std::max(1, (channels + 1) / 2));
  m_pairs.resize(pairCount);
  for(auto& pair : m_pairs)
  {
    if(!pair)
    {
      pair = std::make_unique<Backend>(*this, m_controls.empty());
      pair->processor = factory();
      pair->processor->buildUserInterface(pair.get());
    }
    pair->processor->init(rate);
    pair->blend = enabled() ? wet() : 0.f;
  }
  m_smooth = 1.f - std::exp(-1.f / (.008f * rate));
}

float Effect::value(std::size_t index) const
{
  return m_values[index].load(std::memory_order_relaxed);
}

void Effect::setValue(std::size_t index, float amount)
{
  if(index < m_controls.size() && std::isfinite(amount))
  {
    const auto& c = m_controls[index];
    m_values[index].store(std::clamp(amount, c.minimum, c.maximum), std::memory_order_relaxed);
  }
}

void Effect::setWet(float wet)
{
  if(std::isfinite(wet))
    m_wet.store(std::clamp(wet, 0.f, 1.f), std::memory_order_relaxed);
}

double Effect::responseMaximumHz(int sampleRate)
{
  return std::min(20000., std::clamp(sampleRate, 8000, 192000) * 0.45);
}

std::vector<double> Effect::frequencyResponse(int sampleRate, std::size_t points) const
{
  if(m_model.plot == Plot::None || points < 2)
    return {};

  const int rate = std::clamp(sampleRate, 8000, 192000);
  const double maxHz = responseMaximumHz(rate);
  const auto frequency = [=](std::size_t i) { return 20. * std::pow(maxHz / 20., double(i) / (points - 1)); };
  const auto db = [](double magnitude) { return 20. * std::log10(std::max(magnitude, 1.e-6)); };
  std::vector<double> response(points);
  if(m_model.plot == Plot::Resonant)
  {
    // Normalize the bilinear transform to the prewarped cutoff of the Faust resonant filters.
    const double cutoff = std::min(double(value(0)), rate * 0.45);
    const double q = value(1);
    const double warpedCutoff = std::tan(std::numbers::pi * cutoff / rate);
    for(std::size_t i = 0; i < points; ++i)
    {
      const double ratio = std::tan(std::numbers::pi * frequency(i) / rate) / warpedCutoff;
      const double denominator = std::hypot(1. - ratio * ratio, ratio / q);
      const double numerator = m_model.key == "lowpass" ? 1.
                               : m_model.key == "highpass" ? ratio * ratio : ratio;
      response[i] = db(numerator / denominator);
    }
    return response;
  }

  // The EQ uses Faust shelf and peaking sections. Measure a separate processor
  // so the display follows their exact shapes without disturbing the live state.
  auto probe = create(m_model.key, rate);
  for(std::size_t i = 0; i < m_controls.size(); ++i)
    *probe->m_pairs.front()->zones[i] = value(i);
  const int size = rate > 96000 ? 32768 : rate > 48000 ? 16384 : 8192;
  std::vector<std::complex<double>> spectrum(std::size_t(size), std::complex<double>{});
  std::array<float, 128> input{}, output{}, unused{};
  float* inputs[] = {input.data(), input.data()};
  float* outputs[] = {output.data(), unused.data()};
  for(int offset = 0; offset < rate / 4; offset += int(input.size()))
    probe->m_pairs.front()->processor->compute(int(input.size()), inputs, outputs);
  input[0] = 1.f;
  for(int offset = 0; offset < size; offset += int(input.size()))
  {
    probe->m_pairs.front()->processor->compute(int(input.size()), inputs, outputs);
    input[0] = 0.f;
    for(std::size_t i = 0; i < input.size(); ++i)
      spectrum[std::size_t(offset) + i] = output[i];
  }

  for(int i = 1, j = 0; i < size; ++i)
  {
    int bit = size >> 1;
    for(; j & bit; bit >>= 1)
      j ^= bit;
    j ^= bit;
    if(i < j)
      std::swap(spectrum[i], spectrum[j]);
  }
  for(int span = 2; span <= size; span <<= 1)
  {
    const auto rotation = std::polar(1., -2. * std::numbers::pi / span);
    for(int offset = 0; offset < size; offset += span)
    {
      std::complex<double> phase{1.};
      for(int i = 0; i < span / 2; ++i)
      {
        const auto even = spectrum[offset + i];
        const auto odd = spectrum[offset + i + span / 2] * phase;
        spectrum[offset + i] = even + odd;
        spectrum[offset + i + span / 2] = even - odd;
        phase *= rotation;
      }
    }
  }
  for(std::size_t i = 0; i < points; ++i)
  {
    const double bin = frequency(i) * size / rate;
    const auto index = std::size_t(bin);
    const double fraction = bin - index;
    response[i] = db(std::lerp(std::abs(spectrum[index]), std::abs(spectrum[index + 1]), fraction));
  }
  return response;
}

void Effect::process(float* audio, int frames, int channels, bool chainEnabled) noexcept
{
  constexpr int block = 64;
  float left[block], right[block], outLeft[block], outRight[block];
  float* input[] = {left, right};
  float* output[] = {outLeft, outRight};
  const float goal = chainEnabled && enabled() ? wet() : 0.f;
  float peak = 0.f;

  for(std::size_t lane = 0; lane < m_pairs.size() && lane * 2 < std::size_t(channels); ++lane)
  {
    auto& pair = *m_pairs[lane];
    for(std::size_t i = 0; i < m_controls.size(); ++i)
      *pair.zones[i] = value(i);

    const int channel = int(lane * 2);
    const bool stereo = channel + 1 < channels;
    for(int offset = 0; offset < frames; offset += block)
    {
      const int count = std::min(frames - offset, block);
      for(int i = 0; i < count; ++i)
      {
        const auto* frame = audio + (offset + i) * channels + channel;
        left[i] = finiteSample(frame[0]);
        right[i] = stereo ? finiteSample(frame[1]) : left[i];
      }
      pair.processor->compute(count, input, output);
      for(int i = 0; i < count; ++i)
      {
        pair.blend += (goal - pair.blend) * m_smooth;
        auto* frame = audio + (offset + i) * channels + channel;
        const float l = std::clamp(left[i] + pair.blend * (finiteSample(outLeft[i]) - left[i]), -16.f, 16.f);
        const float r = std::clamp(right[i] + pair.blend * (finiteSample(outRight[i]) - right[i]), -16.f, 16.f);
        if(stereo)
        {
          frame[0] = l;
          frame[1] = r;
          peak = std::max({peak, std::abs(l), std::abs(r)});
        }
        else
        {
          frame[0] = 0.5f * (l + r);
          peak = std::max(peak, std::abs(frame[0]));
        }
      }
    }
  }
  float previous = m_output_peak.load(std::memory_order_relaxed);
  while(peak > previous && !m_output_peak.compare_exchange_weak(previous, peak, std::memory_order_relaxed))
  {
  }
}

void Chain::replace(List effects)
{
  auto replacement = std::make_unique<const List>(std::move(effects));
  {
    std::lock_guard lock(m_lock);
    m_pending.swap(replacement);
    m_dirty.store(true, std::memory_order_release);
  }
}

std::size_t Chain::memoryFor(const List& effects, int channels)
{
  std::size_t bytes{};
  for(const auto& effect : effects)
    bytes += Effect::memoryFor(effect->model().key, channels);
  return bytes;
}

bool Chain::prepare(int sampleRate, int channels)
{
  std::lock_guard lock(m_lock);
  const bool pending = m_dirty.load(std::memory_order_relaxed);
  const auto& desired = pending ? m_pending : m_current;
  if(desired && memoryFor(*desired, channels) > memoryBudget)
    return false;
  if(pending)
  {
    m_current.swap(m_pending);
    m_dirty.store(false, std::memory_order_relaxed);
  }
  if(m_current)
    for(const auto& effect : *m_current)
      effect->prepare(sampleRate, channels);
  return true;
}

void Chain::process(float* audio, int frames, int channels) noexcept
{
  if(m_dirty.load(std::memory_order_acquire))
    if(std::unique_lock lock(m_lock, std::try_to_lock); lock)
    {
      // The retired list stays in m_pending until the next edit, which frees it off the audio thread.
      m_current.swap(m_pending);
      m_dirty.store(false, std::memory_order_relaxed);
    }
  if(m_current)
  {
    const bool enabled = m_enabled.load(std::memory_order_relaxed);
    for(const auto& effect : *m_current)
      effect->process(audio, frames, channels, enabled);
  }
}
}
