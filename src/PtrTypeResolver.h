#ifndef LLVM_PTR_TYPE_RESOLVER_H
#define LLVM_PTR_TYPE_RESOLVER_H

#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/PassPlugin.h"
#include "llvm/IR/PassManager.h"
#include "Analyzer.h"
#include "Printer.h"
#include "Checker.h"

namespace ptr {

class PtrTypeResolver : public llvm::PassInfoMixin<PtrTypeResolver> {
public:
  llvm::PreservedAnalyses run(llvm::Module& M, llvm::ModuleAnalysisManager&);
};

}

#endif