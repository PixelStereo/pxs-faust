// The built-in synthesizer renders sound; a compiler without its libfaust says so.
#include <pxs/faust/Processor.h>

#include <cmath>
#include <cstdio>

using namespace pxs::faust;

// With "compile": a program through the installed libfaust, skipped (77) when there is none.
static int compile()
{
  std::string error;
  auto program = compileProgram("g = hslider(\"gain\", .5, 0, 1, .01); process = _*g, _*g;", ".", 48000,
                                {{"faust"}, ""}, &error);
  if(!program && (error == "libfaust not found" || error.rfind("Missing libfaust API", 0) == 0))
    return 77;
  if(!program)
  {
    std::puts(error.c_str());
    return 1;
  }
  if(program->inputs() != 2 || program->outputs() != 2 || program->controls().size() != 1)
    return 2;
  float one[8] = {1, 1, 1, 1, 1, 1, 1, 1}, left[8], right[8];
  float* in[] = {one, one};
  float* out[] = {left, right};
  program->compute(8, in, out);
  return left[7] == .5f && right[7] == .5f ? 0 : 3;
}

int main(int argc, char**)
{
  if(argc > 1)
    return compile();
  auto synth = makeSynth(48000);
  if(!synth || !synth->supported() || synth->controls().empty() || synth->inputs() != 4 || synth->outputs() != 1)
    return 1;
  for(std::size_t i = 0; i < synth->controls().size(); ++i)
    if(synth->controls()[i].label == "gate")
      synth->set(i, 1);
  float zero[64] = {}, mono[64];
  float* in[] = {zero, zero, zero, zero};
  float* out[] = {mono};
  double energy = 0;
  for(int block = 0; block < 100; ++block)
  {
    synth->compute(64, in, out);
    for(float v : mono)
      energy += v * v;
  }
  if(!(energy > 0) || !std::isfinite(energy))
    return 2;
  std::string error;
  if(compileProgram("process = _;", ".", 48000, {{"/nowhere/faust"}, ""}, &error) || error.empty())
    return 3;
  std::puts("ok");
  return 0;
}
