#ifndef PTR_TYPE_PRINTER_H
#define PTR_TYPE_PRINTER_H

#include "Analyzer.h"

namespace ptr {

class Printer {
  llvm::raw_ostream &OS;
  const Analyzer *AZ;
  // Batch buffer: all print* calls write here, flushed to OS at printModule end
  std::string buf;
  llvm::raw_string_ostream stream;

  void printValTy(Instruction *I, Value *V);
  void printGlobalValTy(Value *V);
  void printFn(Function *F);
  void printBlock(BasicBlock *B);
  void printInst(Instruction *I);

  void printCommonInst(Instruction *I);
  void printCallBase(llvm::CallBase *I);
  void printReturnInst(llvm::ReturnInst *I);
  void printSwitchInst(llvm::SwitchInst *I);
  void printIndirectBrInst(llvm::IndirectBrInst *I);
  void printBinaryOpInst(Instruction *I);
  void printExtractValueInst(llvm::ExtractValueInst *I);
  void printInsertValueInst(llvm::InsertValueInst *I);
  void printAllocaInst(llvm::AllocaInst *I);
  void printLoadInst(llvm::LoadInst *I);
  void printAtomicRMWInst(llvm::AtomicRMWInst *I);
  void printGetElementPtrInst(llvm::GetElementPtrInst *I);
  void printTurnToInst(Instruction *I);
  void printCmpInst(Instruction *I);
  void printPHINode(llvm::PHINode *I);
  void printInvokeInst(llvm::InvokeInst *I);
  void printCallBrInst(llvm::CallBrInst *I);

public:
  Printer(llvm::raw_ostream &os, const Analyzer *az) : OS(os), AZ(az), stream(buf) {}
  void printModule(Module *M);
};

}

#endif