#pragma once

// A running Faust program and its controls, with no Faust type in sight: the built-in synthesizer, or a user's .dsp compiled
// by libfaust, which is loaded when first used (building needs no libfaust).
#include <memory>
#include <string>
#include <vector>

namespace pxs::faust
{
struct ProcessorControl
{
  std::string label;
  float initial, minimum, maximum, step;
};

class Processor
{
public:
  static constexpr std::size_t maxControls = 128;
  virtual ~Processor() = default;
  virtual int inputs() const = 0;
  virtual int outputs() const = 0;
  // In the order the program declares them; buttons go from 0 to 1.
  virtual const std::vector<ProcessorControl>& controls() const = 0;
  // false: a soundfile widget, a range that makes no sense or more than maxControls (those are left out).
  virtual bool supported() const = 0;
  // The two below are for the audio thread: no lock, no allocation.
  virtual void set(std::size_t control, float value) noexcept = 0;
  virtual void compute(int frames, float** in, float** out) noexcept = 0;
};

// NyxSynth (src/instruments/NyxSynth.dsp), generated C++: needs nothing at run time.
std::unique_ptr<Processor> makeSynth(int sampleRate);

struct CompilerOptions
{
  // libfaust, tried in order: a path or a bare name, with or without the platform's prefix and suffix.
  std::vector<std::string> libraries;
  // The folder of stdfaust.lib.
  std::string standardLibraries;
};
// Compiles with libfaust's interpreter. `directory` is where the program's own imports are looked for. nullptr: `error` says
// why. Not for the audio thread.
std::unique_ptr<Processor> compileProgram(const std::string& source, const std::string& directory, int sampleRate,
                                          const CompilerOptions& options, std::string* error);
} // namespace pxs::faust
