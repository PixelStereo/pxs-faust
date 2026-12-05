#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <string_view>
#include <vector>

namespace pxs::faust
{
enum class Plot { None, Resonant, Equalizer };

struct Model
{
  std::string_view key, name;
  float wet;
  Plot plot{Plot::None};
};

enum class ControlScale { Linear, Logarithmic };

struct Control
{
  std::string_view name;
  float minimum, maximum, initial, step;
  std::string_view unit;
  ControlScale scale{ControlScale::Linear};
};

extern const std::array<Model, 13> models;

class Effect
{
public:
  ~Effect();
  static std::shared_ptr<Effect> create(std::string_view key, int sampleRate, int channels = 2);
  static std::size_t memoryFor(std::string_view key, int channels);

  const Model& model() const { return m_model; }
  const std::vector<Control>& controls() const { return m_controls; }
  float value(std::size_t index) const;
  // Log-spaced gain in dB from 20 Hz to responseMaximumHz(sampleRate), excluding wet and bypass.
  std::vector<double> frequencyResponse(int sampleRate, std::size_t points = 160) const;
  static double responseMaximumHz(int sampleRate);
  void setValue(std::size_t index, float value);
  float wet() const { return m_wet.load(std::memory_order_relaxed); }
  void setWet(float wet);
  bool enabled() const { return m_enabled.load(std::memory_order_relaxed); }
  void setEnabled(bool enabled) { m_enabled.store(enabled, std::memory_order_relaxed); }
  // Peak after the wet/dry mix, including the dry signal while bypassed.
  float takeOutputPeak() { return m_output_peak.exchange(0.f, std::memory_order_relaxed); }

private:
  friend class Chain;
  explicit Effect(const Model& model);
  void prepare(int sampleRate, int channels);
  void process(float* audio, int frames, int channels, bool enabled) noexcept;

  struct Backend;
  const Model& m_model;
  std::vector<std::unique_ptr<Backend>> m_pairs;
  std::vector<Control> m_controls;
  std::array<std::atomic<float>, 128> m_values{};
  std::atomic<float> m_wet;
  std::atomic<float> m_output_peak{};
  std::atomic<bool> m_enabled{true};
  float m_smooth{};
};

class Chain
{
public:
  using List = std::vector<std::shared_ptr<Effect>>;
  static constexpr std::size_t maxEffects = 16;
  static constexpr std::size_t memoryBudget = 256 * 1024 * 1024;

  void replace(List effects);
  void setEnabled(bool enabled) { m_enabled.store(enabled, std::memory_order_relaxed); }
  bool prepare(int sampleRate, int channels = 2); // audio stopped
  static std::size_t memoryFor(const List& effects, int channels);
  void process(float* audio, int frames, int channels) noexcept;

private:
  std::mutex m_lock;
  std::unique_ptr<const List> m_pending, m_current;
  std::atomic<bool> m_dirty{false};
  std::atomic<bool> m_enabled{true};
};
}
