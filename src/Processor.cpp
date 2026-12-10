#include <pxs/faust/Processor.h>

#include "faust/dsp/dsp.h"
#include "faust/gui/UI.h"
#include "faust/gui/meta.h"
#include "generated/NyxFaustSynth.h"

#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wextern-c-compat" // the C interface's opaque empty structs
#endif
#include "faust/dsp/interpreter-dsp-c.h"
#include "faust/gui/CGlue.h"
#ifdef __clang__
#pragma clang diagnostic pop
#endif

#include <algorithm>
#include <cmath>
#include <mutex>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace pxs::faust
{
namespace
{
class Hosted final : public Processor, public UI
{
public:
  Hosted(std::unique_ptr<::dsp> program, int rate) : m_program(std::move(program))
  {
    m_program->init(rate);
    m_program->buildUserInterface(static_cast<UI*>(this));
  }
  int inputs() const override { return m_program->getNumInputs(); }
  int outputs() const override { return m_program->getNumOutputs(); }
  const std::vector<ProcessorControl>& controls() const override { return m_controls; }
  bool supported() const override { return m_supported; }
  void set(std::size_t control, float value) noexcept override
  {
    if(control < m_zones.size())
      *m_zones[control] = value;
  }
  void compute(int frames, float** in, float** out) noexcept override { m_program->compute(frames, in, out); }

  void openTabBox(const char*) override {}
  void openHorizontalBox(const char*) override {}
  void openVerticalBox(const char*) override {}
  void closeBox() override {}
  void addButton(const char* l, float* z) override { add(l, z, 0, 0, 1, 1); }
  void addCheckButton(const char* l, float* z) override { add(l, z, 0, 0, 1, 1); }
  void addVerticalSlider(const char* l, float* z, float v, float lo, float hi, float step) override { add(l, z, v, lo, hi, step); }
  void addHorizontalSlider(const char* l, float* z, float v, float lo, float hi, float step) override { add(l, z, v, lo, hi, step); }
  void addNumEntry(const char* l, float* z, float v, float lo, float hi, float step) override { add(l, z, v, lo, hi, step); }
  void addHorizontalBargraph(const char*, float*, float, float) override {}
  void addVerticalBargraph(const char*, float*, float, float) override {}
  void addSoundfile(const char*, const char*, Soundfile**) override { m_supported = false; }

private:
  void add(const char* label, float* zone, float initial, float low, float high, float step)
  {
    if(m_zones.size() >= maxControls || !std::isfinite(initial) || !std::isfinite(low) || !std::isfinite(high) || low > high)
    {
      m_supported = false;
      return;
    }
    if(std::find(m_zones.begin(), m_zones.end(), zone) != m_zones.end())
      return;
    m_zones.push_back(zone);
    m_controls.push_back({label, initial, low, high, step});
  }

  std::unique_ptr<::dsp> m_program;
  std::vector<float*> m_zones;
  std::vector<ProcessorControl> m_controls;
  bool m_supported = true;
};

std::mutex factoryMutex;

#define PXS_FAUST_API(X)                                                                                               \
  X(createCInterpreterDSPFactoryFromString) X(deleteCInterpreterDSPFactory) X(createCInterpreterDSPInstance)          \
  X(deleteCInterpreterDSPInstance) X(getNumInputsCInterpreterDSPInstance) X(getNumOutputsCInterpreterDSPInstance)     \
  X(initCInterpreterDSPInstance) X(instanceInitCInterpreterDSPInstance) X(instanceConstantsCInterpreterDSPInstance)   \
  X(instanceResetUserInterfaceCInterpreterDSPInstance) X(instanceClearCInterpreterDSPInstance)                        \
  X(getSampleRateCInterpreterDSPInstance) X(metadataCInterpreterDSPInstance)                                          \
  X(buildUserInterfaceCInterpreterDSPInstance) X(computeCInterpreterDSPInstance)

struct Runtime
{
#define DECLARE(name) decltype(&::name) name = nullptr;
  PXS_FAUST_API(DECLARE)
#undef DECLARE
  bool loaded = false;
};

// Symbols stay local (and are preferred by the library itself): Debian's libfaust embeds LLVM, which otherwise interposes on a
// separate LLVM (Mesa's lavapipe) and can hang shader compilation. Never unloaded.
void* open(const std::string& name)
{
#if defined(_WIN32)
  const int size = MultiByteToWideChar(CP_UTF8, 0, name.c_str(), -1, nullptr, 0);
  std::wstring wide(std::size_t(size > 0 ? size : 1), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, name.c_str(), -1, wide.data(), size);
  return reinterpret_cast<void*>(LoadLibraryW(wide.c_str()));
#else
  int flags = RTLD_NOW | RTLD_LOCAL | RTLD_NODELETE;
#if defined(__GLIBC__)
  flags |= RTLD_DEEPBIND;
#endif
  return dlopen(name.c_str(), flags);
#endif
}

std::vector<std::string> spellings(const std::string& name)
{
#if defined(_WIN32)
  const char *prefix = "lib", *suffix = ".dll";
#elif defined(__APPLE__)
  const char *prefix = "lib", *suffix = ".dylib";
#else
  const char *prefix = "lib", *suffix = ".so";
#endif
  const auto slash = name.find_last_of("/\\");
  const std::string folder = slash == std::string::npos ? "" : name.substr(0, slash + 1);
  const std::string file = name.substr(folder.size());
  return {name, name + suffix, folder + prefix + file + suffix};
}

// Loaded once; a failed attempt is tried again at the next call. Under factoryMutex.
const Runtime* runtime(const std::vector<std::string>& libraries, std::string& error)
{
  static Runtime api;
  if(api.loaded)
    return &api;
  error = "libfaust not found";
  for(const auto& library : libraries)
    for(const auto& candidate : spellings(library))
    {
      void* handle = open(candidate);
      if(!handle)
        continue;
      Runtime found;
#if defined(_WIN32)
#define SYMBOL(name) reinterpret_cast<void*>(GetProcAddress(reinterpret_cast<HMODULE>(handle), name))
#else
#define SYMBOL(name) dlsym(handle, name)
#endif
#define RESOLVE(name)                                                                                                  \
  found.name = reinterpret_cast<decltype(found.name)>(SYMBOL(#name));                                                 \
  if(!found.name)                                                                                                     \
  {                                                                                                                    \
    error = "Missing libfaust API: " #name;                                                                           \
    return nullptr;                                                                                                    \
  }
      PXS_FAUST_API(RESOLVE)
#undef RESOLVE
#undef SYMBOL
      found.loaded = true;
      api = found;
      return &api;
    }
  return nullptr;
}

class Program final : public ::dsp
{
public:
  Program(const Runtime& r, interpreter_dsp_factory* f, interpreter_dsp* i) : api(r), factory(f), instance(i) {}
  ~Program() override
  {
    std::lock_guard<std::mutex> lock(factoryMutex);
    api.deleteCInterpreterDSPInstance(instance);
    api.deleteCInterpreterDSPFactory(factory);
  }
  int getNumInputs() override { return api.getNumInputsCInterpreterDSPInstance(instance); }
  int getNumOutputs() override { return api.getNumOutputsCInterpreterDSPInstance(instance); }
  int getSampleRate() override { return api.getSampleRateCInterpreterDSPInstance(instance); }
  void init(int rate) override { api.initCInterpreterDSPInstance(instance, rate); }
  void instanceInit(int rate) override { api.instanceInitCInterpreterDSPInstance(instance, rate); }
  void instanceConstants(int rate) override { api.instanceConstantsCInterpreterDSPInstance(instance, rate); }
  void instanceResetUserInterface() override { api.instanceResetUserInterfaceCInterpreterDSPInstance(instance); }
  void instanceClear() override { api.instanceClearCInterpreterDSPInstance(instance); }
  ::dsp* clone() override { return nullptr; } // each load makes its own factory and instance
  void metadata(Meta* meta) override
  {
    MetaGlue glue{meta, [](void* p, const char* key, const char* value) { static_cast<Meta*>(p)->declare(key, value); }};
    api.metadataCInterpreterDSPInstance(instance, &glue);
  }
  void buildUserInterface(UI* ui) override
  {
    UIGlue glue{};
    buildUIGlue(&glue, ui, false);
    api.buildUserInterfaceCInterpreterDSPInstance(instance, &glue);
  }
  void compute(int count, float** in, float** out) override { api.computeCInterpreterDSPInstance(instance, count, in, out); }

private:
  const Runtime& api;
  interpreter_dsp_factory* factory;
  interpreter_dsp* instance;
};
} // namespace

std::unique_ptr<Processor> makeSynth(int sampleRate)
{
  return std::make_unique<Hosted>(std::make_unique<NyxFaustSynth>(), sampleRate);
}

std::unique_ptr<Processor> compileProgram(const std::string& source, const std::string& directory, int sampleRate,
                                          const CompilerOptions& options, std::string* error)
{
  std::unique_ptr<::dsp> program;
  {
    std::lock_guard<std::mutex> lock(factoryMutex);
    std::string why;
    const Runtime* api = runtime(options.libraries, why);
    if(!api)
    {
      if(error)
        *error = why;
      return {};
    }
    char message[4096] = {};
    const char* args[] = {"-I", directory.c_str(), "-I", options.standardLibraries.c_str()};
    auto* factory = api->createCInterpreterDSPFactoryFromString("pxs-faust", source.c_str(), 4, args, message);
    if(!factory)
    {
      if(error)
        *error = message;
      return {};
    }
    auto* instance = api->createCInterpreterDSPInstance(factory);
    if(!instance)
    {
      api->deleteCInterpreterDSPFactory(factory);
      if(error)
        *error = "Cannot create Faust DSP instance";
      return {};
    }
    program = std::make_unique<Program>(*api, factory, instance);
  } // released before a Program can be destroyed: its destructor takes the lock
  return std::make_unique<Hosted>(std::move(program), sampleRate);
}
} // namespace pxs::faust
