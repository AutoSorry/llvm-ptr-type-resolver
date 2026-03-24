#include "PtrTypeResolver.h"

namespace ptr {

llvm::PreservedAnalyses PtrTypeResolver::run(
  llvm::Module& M, 
  llvm::ModuleAnalysisManager&) {

  Statistic stat;
  llvm::Timer ATimer{"analysis-time", "Total Analysis Timing", stat.moduleTimerGroup};
  llvm::Timer PTimer{"print-time", "Total Print Timing", stat.moduleTimerGroup};
  llvm::Timer CTimer{"check-time", "Total Check Timing", stat.moduleTimerGroup};

  ATimer.startTimer();
  Analyzer analyzer(&stat);
  analyzer.initModule(&M);
  analyzer.visitModule(&M);
  ATimer.stopTimer();

  CTimer.startTimer();
  Checker checker(&analyzer, &stat);
  checker.checkModule(&M);
  CTimer.stopTimer();

  PTimer.startTimer();
  Printer printer(llvm::outs(), &analyzer);
  printer.printModule(&M);
  PTimer.stopTimer();
  
  llvm::outs() << "\n--- Results ---\n";
  llvm::outs() << "Function Count: " << stat.fnCnt << "\n";
  llvm::outs() << "Instruction Count: " << stat.instCnt << "\n";
  llvm::outs() << "Pointer Count: " << stat.ptrCnt << "\n";
  llvm::outs() << "Detect Count: " << stat.detect << "\n";
  llvm::outs() << "Source Pointer Count: " << stat.src << "\n";
  llvm::outs() << "Correct Count: " << stat.correct << "\n";
  llvm::outs() << "\n\n";
  
  return llvm::PreservedAnalyses();
}

}

extern "C" LLVM_ATTRIBUTE_WEAK ::llvm::PassPluginLibraryInfo
llvmGetPassPluginInfo() {
  return {
    LLVM_PLUGIN_API_VERSION,
    "PtrTypeResolver",
    LLVM_VERSION_STRING,
    [](llvm::PassBuilder &PB) {
      PB.registerPipelineParsingCallback(
        [](llvm::StringRef Name, 
          llvm::ModulePassManager &MPM, 
          llvm::ArrayRef<llvm::PassBuilder::PipelineElement>) {
          
          if (Name == "ptr-type-resolver") {
            MPM.addPass(ptr::PtrTypeResolver());
            return true;
          }
          return false;
        }
      );
    }
  };
}