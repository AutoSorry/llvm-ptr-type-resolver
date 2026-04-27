#ifndef PTR_TYPE_ANALYZER_H
#define PTR_TYPE_ANALYZER_H

#include "Utils.h"

namespace ptr {

using llvm::errs;

class Analyzer {
  TypePool pool;
  DenseMap<Instruction *, InstInfo> instInfoMap;
  DenseMap<BasicBlock *, BlockInfo> blockInfoMap;
  DenseMap<Value *, GlobalValInfo> globalInfoMap;
  DenseMap<Value *, StructInfo> structInfoMap;
  DenseMap<Function *, FnInfo> fnInfoMap;
  WorkList<Function *> fnWorkList;
  StringMap<StructInfo> globalStructMap;
  ClibInfo clib;
  Statistic *stat;
  bool debug;

  void buildFnInfo(Function *F);
  void buildBlockEdges(Function *F);

  void visitFn(Function *F);
  void initFn(Function *F);
  void initBlock(BasicBlock *B);
  void initInst(Instruction *I);

  bool visitBlock(BasicBlock *B);
  bool visitInst(Instruction *I);

  bool updateFromGlobal(Instruction *I, Value *V);
  bool updateValTyInInst(Instruction *I, Value *V, const PType *T);
  bool updateNestTyInInst(Instruction *I, Value *V, const PType *T);
  bool visitAggType(Instruction *I, const PType *T, Value *V, size_t index);
  bool visitGEPType(llvm::GetElementPtrInst *I, const PType *T, Value *V, size_t index);

  bool visitReturnInst(llvm::ReturnInst *I);
  bool visitCallBase(llvm::CallBase *I);
  bool visitExtractElementInst(llvm::ExtractElementInst *I);
  bool visitInsertElementInst(llvm::InsertElementInst *I);
  bool visitShuffleVectorInst(llvm::ShuffleVectorInst *I);
  bool visitExtractValueInst(llvm::ExtractValueInst *I);
  bool visitInsertValueInst(llvm::InsertValueInst *I);
  bool visitLoadInst(llvm::LoadInst *I);
  bool visitStoreInst(llvm::StoreInst *I);
  bool visitAtomicCmpXchgInst(llvm::AtomicCmpXchgInst *I);
  bool visitAtomicRWMInst(llvm::AtomicRMWInst *AI);
  bool visitGetElementPtrInst(llvm::GetElementPtrInst *I);
  bool visitICmpInst(llvm::ICmpInst *I);
  bool visitPHINode(llvm::PHINode *I);
  bool visitSelectInst(llvm::SelectInst *I);

public:
  Analyzer(Statistic *s) : clib(pool), stat(s) {}
  void initModule(Module *M);
  void visitModule(Module *M);
  const PType *getValTy(Instruction *I, Value *V) const;
  const PStructTy *getGlobalStructTy(string name) const;
  const PType *getGlobalTy(Value *V) const;
  const PFnTy *getFnTy(Function *F) const;
};

}

#endif