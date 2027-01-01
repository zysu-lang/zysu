// LLVM and LLD behind one C entry point (docs 0024).
//
// The zysu compiler loads this library with dlopen. zysu cannot call a C
// pointer, so it asks bsearch to do it: zysu_toolchain has the shape of a
// comparison function and bsearch calls it once, with the request and the
// place of the reply, over an array of one element.
//
// Request: NUL-terminated fields, one after the other. The first is the number
// of fields after the second; the second is the size of the place of the
// reply. Then comes the operation:
//   describe PROTOCOL?: protocol, LLVM version, processor and its features, one per line
//   compile TRIPLE CPU LEVEL RELOCATION SECTIONS SANITIZER JOBS (FORM NAME IR OUTPUT)*
//   link    FORMAT ARGUMENT*
//   lines   TRIPLE FUNCTIONS KEPT OUTPUT FILE*
//   place   PROGRAM NAMES
// A zysu that says no protocol is of the protocol 3, which has not the last two: the published one, that builds the next.
// CPU "native" is the processor of this computer. LEVEL is 0, 2, 3 or z.
// RELOCATION is pic or static. SANITIZER is empty, thread or address. FORM is obj, thin or full. An empty OUTPUT
// compiles and writes nothing. FORMAT is elf or, on macOS, macho.
// lines makes the object OUTPUT with the table of lines.h, and OUTPUT.names with
// the functions of its slots, which place then gives their addresses in PROGRAM.
//
// Reply: a NUL-terminated UTF-8 text, cut to its place: what describe found, the
// bytes that place changed, or the errors. The function returns 0 on success, which bsearch reports as found.

#include "lines.h"

#include "lld/Common/Driver.h"
#include "llvm/Analysis/CGSCCPassManager.h"
#include "llvm/Analysis/LoopAnalysisManager.h"
#include "llvm/Analysis/RuntimeLibcallInfo.h"
#include "llvm/Analysis/TargetLibraryInfo.h"
#include "llvm/Analysis/TargetTransformInfo.h"
#include "llvm/AsmParser/Parser.h"
#include "llvm/Bitcode/BitcodeWriterPass.h"
#include "llvm/Config/llvm-config.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/DiagnosticHandler.h"
#include "llvm/IR/DiagnosticInfo.h"
#include "llvm/IR/DiagnosticPrinter.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/LegacyPassManager.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/PassInstrumentation.h"
#include "llvm/IR/Verifier.h"
#include "llvm/MC/MCSubtargetInfo.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/StandardInstrumentations.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/CrashRecoveryContext.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/JSON.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Support/thread.h"
#include "llvm/Target/TargetMachine.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"
#include "llvm/Transforms/IPO/ThinLTOBitcodeWriter.h"
#include "llvm/Transforms/Instrumentation/AddressSanitizer.h"
#include "llvm/Transforms/Instrumentation/ThreadSanitizer.h"
#include "llvm/Transforms/Utils/ModuleUtils.h"

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

LLD_HAS_DRIVER(elf)
#ifdef __APPLE__
LLD_HAS_DRIVER(macho)
#endif

using namespace llvm;

namespace {

constexpr unsigned StackBytes = 64u << 20;

struct Settings {
  Triple triple;
  std::string cpu;
  std::string features;
  char level;
  bool pic;
  bool sections;
  StringRef sanitizer;
};

struct Part {
  StringRef form;
  const char *name;
  const char *ir;
  const char *output;
  std::string said;
  bool built = false;
};

thread_local std::string *Fatal = nullptr;

void fatal(void *, const char *reason, bool) {
  std::string text = (Twine("LLVM ERROR: ") + reason + "\n").str();
  if (Fatal)
    *Fatal += text;
  else
    errs() << text;
  sys::Process::Exit(1);
}

struct Errors : DiagnosticHandler {
  std::string &said;
  bool &failed;
  Errors(std::string &said, bool &failed) : said(said), failed(failed) {}

  bool handleDiagnostics(const DiagnosticInfo &found) override {
    if (found.getSeverity() != DS_Error)
      return true;
    failed = true;
    raw_string_ostream out(said);
    if (auto *located = dyn_cast<DiagnosticInfoSrcMgr>(&found)) {
      located->getSMDiag().print(nullptr, out, false);
      return true;
    }
    out << "error: ";
    DiagnosticPrinterRawOStream printer(out);
    found.print(printer);
    out << "\n";
    return true;
  }
};

void prepare() {
  static std::once_flag once;
  std::call_once(once, [] {
    InitializeAllTargetInfos();
    InitializeAllTargets();
    InitializeAllTargetMCs();
    InitializeAllAsmPrinters();
    InitializeAllAsmParsers();
    install_fatal_error_handler(fatal);
  });
}

std::string hostFeatures() {
  std::vector<std::string> all;
  for (const auto &feature : sys::getHostCPUFeatures())
    all.push_back((feature.second ? "+" : "-") + feature.first().str());
  llvm::sort(all);
  return join(all, ",");
}

// On arm64 LLVM uses GlobalISel for the optnone functions and SelectionDAG for
// the others. On macOS they do not agree on an i1 inside an aggregate that goes
// on the stack: one writes a byte, and the other reads four. So a function would
// get other values than the ones that it was called with. LLD forgets what was
// set before it, and has to be told in its arguments.
const char *const OneSelector = "-global-isel=0";

const Target *targetOf(const Settings &s, std::string &said) {
  std::string why;
  const Target *target = TargetRegistry::lookupTarget(s.triple, why);
  if (!target) {
    said += "error: " + why + "\n";
    return nullptr;
  }
  std::unique_ptr<MCSubtargetInfo> chosen(target->createMCSubtargetInfo(s.triple, "", ""));
  if (!chosen || (!s.cpu.empty() && !chosen->isCPUStringValid(s.cpu))) {
    said += "error: unknown processor '" + s.cpu + "' for " + s.triple.str() + "\n";
    return nullptr;
  }
  return target;
}

std::unique_ptr<TargetMachine> machineOf(const Settings &s, const Target &target) {
  TargetOptions options;
  options.UseInitArray = true;
  options.EmitAddrsig = !s.triple.isOSBinFormatMachO();
  options.FunctionSections = s.sections;
  options.DataSections = s.sections;
  options.DebuggerTuning = s.triple.isOSDarwin() ? DebuggerKind::LLDB : DebuggerKind::GDB;
  auto level = s.level == '0' ? CodeGenOptLevel::None : s.level == '3' ? CodeGenOptLevel::Aggressive : CodeGenOptLevel::Default;
  return std::unique_ptr<TargetMachine>(target.createTargetMachine(
      s.triple, s.cpu, s.features, options, s.pic ? Reloc::PIC_ : Reloc::Static, std::nullopt, level));
}

// The passes that clang adds, with its values and at the same point, for the
// functions that the IR marks with sanitize_thread or sanitize_address.
void addSanitizer(PassBuilder &builder, StringRef sanitizer) {
  builder.registerOptimizerLastEPCallback([sanitizer](ModulePassManager &passes, OptimizationLevel, ThinOrFullLTOPhase) {
    if (sanitizer == "thread") {
      passes.addPass(ModuleThreadSanitizerPass());
      passes.addPass(createModuleToFunctionPassAdaptor(ThreadSanitizerPass()));
    } else if (sanitizer == "address") {
      AddressSanitizerOptions options;
      options.UseAfterScope = true;
      passes.addPass(AddressSanitizerPass(options));
    }
  });
}

// Gives a value to an option of LLVM that only its command line has.
void set(StringRef name, StringRef value) {
  cl::Option *option = cl::getRegisteredOptions().lookup(name);
  if (!option || option->addOccurrence(0, "", value, true))
    report_fatal_error("no option " + name + " in LLVM");
}

// clang -mllvm -tsan-handle-cxx-exceptions=0: a failing zysu process does not
// return from the cleanup that this option adds to each function.
void leaveExceptionsToZysu() {
  set("tsan-handle-cxx-exceptions", "0");
}

void optimize(Module &module, TargetMachine &machine, const Settings &s, StringRef form, const TargetLibraryInfoImpl &library, raw_ostream &out) {
  PipelineTuningOptions tuning;
  tuning.LoopUnrolling = s.level != '0';
  tuning.LoopInterleaving = s.level != '0';
  tuning.LoopVectorization = s.level == '2' || s.level == '3';
  tuning.SLPVectorization = s.level != '0';

  LoopAnalysisManager loops;
  FunctionAnalysisManager functions;
  CGSCCAnalysisManager components;
  ModuleAnalysisManager modules;
  PassInstrumentationCallbacks callbacks;
  StandardInstrumentations standard(module.getContext(), false);
  standard.registerCallbacks(callbacks, &modules);
  PassBuilder builder(&machine, tuning, std::nullopt, &callbacks);
  addSanitizer(builder, s.sanitizer);
  functions.registerPass([&] { return TargetLibraryAnalysis(library); });
  builder.registerModuleAnalyses(modules);
  builder.registerCGSCCAnalyses(components);
  builder.registerFunctionAnalyses(functions);
  builder.registerLoopAnalyses(loops);
  builder.crossRegisterProxies(loops, functions, components, modules);

  auto level = s.level == '0' ? OptimizationLevel::O0 : s.level == '3' ? OptimizationLevel::O3 : OptimizationLevel::O2;
  bool thin = form == "thin", full = form == "full";
  ModulePassManager passes;
  if (level == OptimizationLevel::O0)
    passes = builder.buildO0DefaultPipeline(level, thin ? ThinOrFullLTOPhase::ThinLTOPreLink : full ? ThinOrFullLTOPhase::FullLTOPreLink : ThinOrFullLTOPhase::None);
  else if (thin)
    passes = builder.buildThinLTOPreLinkDefaultPipeline(level);
  else if (full)
    passes = builder.buildLTOPreLinkDefaultPipeline(level);
  else
    passes = builder.buildPerModuleDefaultPipeline(level);

  if (thin) {
    module.addModuleFlag(Module::Error, "EnableSplitLTOUnit", uint32_t(0));
    passes.addPass(ThinLTOBitcodeWriterPass(out, nullptr));
  } else if (full) {
    bool summary = s.triple.getVendor() != Triple::Apple;
    if (summary) {
      module.addModuleFlag(Module::Error, "ThinLTO", uint32_t(0));
      module.addModuleFlag(Module::Error, "EnableSplitLTOUnit", uint32_t(1));
    }
    passes.addPass(BitcodeWriterPass(out, false, summary));
  }
  passes.run(module, modules);
}

bool generate(Module &module, TargetMachine &machine, const Settings &s, const TargetLibraryInfoImpl &library, raw_pwrite_stream &out) {
  legacy::PassManager passes;
  passes.add(createTargetTransformInfoWrapperPass(machine.getTargetIRAnalysis()));
  passes.add(new TargetLibraryInfoWrapperPass(library));
  passes.add(new RuntimeLibraryInfoWrapper(s.triple, machine.Options.ExceptionModel, machine.Options.FloatABIType, machine.Options.EABIVersion, machine.Options.MCOptions.ABIName, machine.Options.VecLib));
  if (machine.addPassesToEmitFile(passes, out, nullptr, CodeGenFileType::ObjectFile, true))
    return false;
  passes.run(module);
  return true;
}

bool saved(const SmallVectorImpl<char> &bytes, StringRef path, std::string &said) {
  std::string staged = (path + ".part" + Twine(sys::Process::getProcessId())).str();
  std::error_code wrong;
  {
    raw_fd_ostream file(staged, wrong, sys::fs::OF_None);
    if (!wrong) {
      file.write(bytes.data(), bytes.size());
      file.close();
      wrong = file.error();
      file.clear_error();
    }
  }
  if (!wrong)
    wrong = sys::fs::rename(staged, path);
  if (wrong) {
    sys::fs::remove(staged);
    said += "error: " + path.str() + ": " + wrong.message() + "\n";
    return false;
  }
  return true;
}

bool compiled(const Settings &s, Part &part) {
  std::string &said = part.said;
  const Target *target = targetOf(s, said);
  if (!target)
    return false;
  std::unique_ptr<TargetMachine> machine = machineOf(s, *target);
  if (!machine) {
    said += "error: LLVM has no code generator for " + s.triple.str() + "\n";
    return false;
  }
  bool failed = false;
  LLVMContext context;
  context.setDiagnosticHandler(std::make_unique<Errors>(said, failed));
  SMDiagnostic wrong;
  std::unique_ptr<Module> module = parseAssembly(MemoryBufferRef(part.ir, part.name), wrong, context);
  if (!module) {
    raw_string_ostream out(said);
    wrong.print(nullptr, out, false);
    return false;
  }
  module->setTargetTriple(s.triple);
  module->setDataLayout(machine->createDataLayout());
  std::string invalid;
  {
    raw_string_ostream out(invalid);
    if (verifyModule(*module, &out)) {
      said += std::string(part.name) + ": error: " + invalid;
      return false;
    }
  }
  TargetLibraryInfoImpl library(s.triple, machine->Options.VecLib);
  SmallVector<char, 0> bytes;
  {
    raw_svector_ostream out(bytes);
    optimize(*module, *machine, s, part.form, library, out);
    if (!failed && part.form == "obj" && !generate(*module, *machine, s, library, out)) {
      said += "error: LLVM cannot write an object for " + s.triple.str() + "\n";
      return false;
    }
  }
  return !failed && (!*part.output || saved(bytes, part.output, said));
}

void compiledSafely(const Settings &s, Part &part) {
  Fatal = &part.said;
  CrashRecoveryContext guard;
  bool built = false;
  if (guard.RunSafely([&] { built = compiled(s, part); }))
    part.built = built;
  else if (CrashRecoveryContext::isCrash(guard.RetCode))
    part.said += std::string(part.name) + ": error: LLVM crashed\n";
  Fatal = nullptr;
}

int describe(ArrayRef<const char *> fields, std::string &said) {
  said = std::string(fields.empty() ? "zysu-toolchain 3" : "zysu-toolchain 4") + "\nLLVM " + LLVM_VERSION_STRING + "\n" + sys::getHostCPUName().str() + "\n" + hostFeatures();
  return 0;
}

int compile(ArrayRef<const char *> fields, std::string &said) {
  if (fields.size() < 7 || (fields.size() - 7) % 4 != 0) {
    said = "error: malformed compile request\n";
    return 1;
  }
  Settings s;
  s.triple = Triple(fields[0]);
  s.cpu = fields[1];
  if (s.cpu == "native") {
    s.cpu = sys::getHostCPUName().str();
    s.features = hostFeatures();
  }
  // As clang does: libgcc picks between LSE and older atomics when it runs.
  if (s.triple.isAArch64() && s.triple.isOSLinux())
    s.features += s.features.empty() ? "+outline-atomics" : ",+outline-atomics";
  s.level = fields[2][0];
  s.pic = StringRef(fields[3]) == "pic";
  s.sections = StringRef(fields[4]) == "1";
  s.sanitizer = fields[5];
  size_t jobs = std::max(1, atoi(fields[6]));
  std::vector<Part> parts;
  for (size_t i = 7; i < fields.size(); i += 4)
    parts.push_back(Part{fields[i], fields[i + 1], fields[i + 2], fields[i + 3]});

  set("global-isel", StringRef(OneSelector).split('=').second);
  if (s.sanitizer == "thread")
    leaveExceptionsToZysu();
  CrashRecoveryContext::Enable();
  std::atomic<size_t> next{0};
  auto work = [&] {
    for (size_t i = next++; i < parts.size(); i = next++)
      compiledSafely(s, parts[i]);
  };
  std::vector<llvm::thread> workers;
  for (size_t i = 0; i < std::min(jobs, parts.size()); i++)
    workers.emplace_back(std::optional<unsigned>(StackBytes), work);
  for (llvm::thread &worker : workers)
    worker.join();
  CrashRecoveryContext::Disable();

  bool failed = false;
  for (const Part &part : parts) {
    said += part.said;
    failed |= !part.built;
  }
  if (failed && said.empty())
    said = "error: LLVM failed without a message\n";
  return failed ? 1 : 0;
}

int link(ArrayRef<const char *> fields, std::string &said) {
  const lld::DriverDef drivers[] = {
      {lld::Gnu, &lld::elf::link},
#ifdef __APPLE__
      {lld::Darwin, &lld::macho::link},
#endif
  };
  StringRef format = fields.empty() ? "" : fields[0];
  if (format != "elf" && format != "macho") {
    said = "error: malformed link request\n";
    return 1;
  }
  std::vector<const char *> arguments{format == "elf" ? "ld.lld" : "ld64.lld", "-mllvm", OneSelector};
  arguments.insert(arguments.end(), fields.begin() + 1, fields.end());
  raw_string_ostream out(said);
  lld::Result result = lld::lldMain(arguments, out, out, drivers);
  if (result.retCode != 0 && said.empty())
    said = std::string(arguments[0]) + ": error: LLD failed without a message\n";
  return result.retCode == 0 ? 0 : 1;
}

// Nothing in the program names the table so that the linker sees it, so it is kept by its own mark.
bool tableObject(const std::string &bytes, const Triple &triple, StringRef path, std::string &said) {
  Settings s;
  s.triple = triple;
  s.level = '0';
  s.pic = true;
  s.sections = false;
  const Target *target = targetOf(s, said);
  std::unique_ptr<TargetMachine> machine = target ? machineOf(s, *target) : nullptr;
  if (!machine)
    return false;
  LLVMContext context;
  Module module("lines", context);
  module.setTargetTriple(triple);
  module.setDataLayout(machine->createDataLayout());
  Constant *data = ConstantDataArray::getString(context, bytes, false);
  auto *table = new GlobalVariable(module, data->getType(), true, GlobalValue::ExternalLinkage, data, "zysu_lines");
  table->setVisibility(GlobalValue::HiddenVisibility);
  table->setAlignment(Align(8));
  table->setSection(triple.isOSBinFormatMachO() ? "__TEXT,__zysu_lines" : ".zysu.lines");
  appendToUsed(module, {table});
  TargetLibraryInfoImpl library(triple, machine->Options.VecLib);
  SmallVector<char, 0> object;
  raw_svector_ostream out(object);
  if (!generate(module, *machine, s, library, out)) {
    said += "error: LLVM cannot write an object for " + triple.str() + "\n";
    return false;
  }
  return saved(object, path, said);
}

int lines(ArrayRef<const char *> fields, std::string &said) {
  if (fields.size() < 4) {
    said = "error: malformed lines request\n";
    return 1;
  }
  LineTable made;
  std::string output = fields[3];
  if (!linesRead(fields[1], fields[2], fields.drop_front(4), made, said) || !tableObject(made.bytes, Triple(fields[0]), output, said))
    return 1;
  std::string names = join(made.names, "\n");
  return saved(SmallVector<char, 0>(names.begin(), names.end()), output + ".names", said) ? 0 : 1;
}

int place(ArrayRef<const char *> fields, std::string &said) {
  if (fields.size() == 2)
    return linesPlaced(fields[0], fields[1], said) ? 0 : 1;
  said = "error: malformed place request\n";
  return 1;
}

int perform(const std::vector<const char *> &fields, std::string &said) {
  StringRef operation = fields.empty() ? "" : fields[0];
  ArrayRef<const char *> rest = ArrayRef<const char *>(fields).drop_front(fields.empty() ? 0 : 1);
  prepare();
  if (operation == "describe")
    return describe(rest, said);
  if (operation == "compile")
    return compile(rest, said);
  if (operation == "link")
    return link(rest, said);
  if (operation == "lines")
    return lines(rest, said);
  if (operation == "place")
    return place(rest, said);
  said = "error: unknown operation " + operation.str() + "\n";
  return 1;
}

} // namespace

extern "C" __attribute__((visibility("default"))) int zysu_toolchain(const void *request, const void *reply) {
  const char *at = static_cast<const char *>(request);
  auto following = [&] { return at += strlen(at) + 1; };
  int count = atoi(at);
  size_t room = strtoull(following(), nullptr, 10);
  std::vector<const char *> fields;
  for (int i = 0; i < count; i++)
    fields.push_back(following());
  std::string said;
  int status = 1;
  llvm::thread worker(std::optional<unsigned>(StackBytes), [&] { status = perform(fields, said); });
  worker.join();
  said = json::fixUTF8(said);
  size_t size = std::min(said.size(), room - 1);
  while (size < said.size() && (said[size] & 0xC0) == 0x80)
    size--;
  char *place = static_cast<char *>(const_cast<void *>(reply));
  memcpy(place, said.data(), size);
  place[size] = 0;
  return status;
}
