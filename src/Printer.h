#ifndef PTR_TYPE_PRINTER_H
#define PTR_TYPE_PRINTER_H

#include "Analyzer.h"

namespace ptr {

class Printer {
  llvm::raw_ostream &OS;
  const Analyzer *AZ;

  void printValTy(Instruction *I, Value *V) const;
  void printGlobalValTy(Value *V) const;
  void printFn(Function *F) const;
  void printBlock(BasicBlock *B) const;
  void printInst(Instruction *I) const;

  void printCommonInst(Instruction *I) const;
  void printCallBase(llvm::CallBase *I) const;
  void printReturnInst(llvm::ReturnInst *I) const;
  void printSwitchInst(llvm::SwitchInst *I) const;
  void printIndirectBrInst(llvm::IndirectBrInst *I) const;
  void printBinaryOpInst(Instruction *I) const;
  void printExtractValueInst(llvm::ExtractValueInst *I) const;
  void printInsertValueInst(llvm::InsertValueInst *I) const;
  void printAllocaInst(llvm::AllocaInst *I) const;
  void printLoadInst(llvm::LoadInst *I) const;
  void printAtomicRMWInst(llvm::AtomicRMWInst *I) const;
  void printGetElementPtrInst(llvm::GetElementPtrInst *I) const;
  void printTurnToInst(Instruction *I) const;
  void printCmpInst(Instruction *I) const;
  void printPHINode(llvm::PHINode *I) const;
  void printInvokeInst(llvm::InvokeInst *I) const;
  void printCallBrInst(llvm::CallBrInst *I) const;

public:
  Printer(llvm::raw_ostream &os, const Analyzer *az) : OS(os), AZ(az) {}
  void printModule(Module *M) const;
};

}

#endif