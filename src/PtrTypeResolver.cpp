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
  
  llvm::outs() << "Function: " << stat.fnCnt << "\n";
  llvm::outs() << "Instruction: " << stat.instCnt << "\n";
  llvm::outs() << "Source: " << stat.src << "\n";
  llvm::outs() << "Detect: " << stat.detect << "\n";
  llvm::outs() << "Correct: " << stat.correct << "\n";
  llvm::outs() << "\n-----------------------------\n";

  PTimer.startTimer();
  Printer printer(llvm::outs(), &analyzer);
  printer.printModule(&M);
  PTimer.stopTimer();
  
  stat.moduleTimerGroup.print(llvm::outs());
  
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