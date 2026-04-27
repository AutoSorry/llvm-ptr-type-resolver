#include "Analyzer.h"
#include "Utils.h"

namespace ptr {

using llvm::errs;
using llvm::isa;
using llvm::dyn_cast;
using llvm::cast;
using llvm::GlobalVariable;
using llvm::GlobalAlias;
using llvm::ConstantExpr;
using llvm::Constant;
using llvm::Argument;
using llvm::AllocaInst;
using llvm::LoadInst;
using llvm::StoreInst;
using llvm::GetElementPtrInst;
using llvm::PHINode;
using llvm::CallInst;
using llvm::InvokeInst;
using llvm::ReturnInst;
using llvm::BranchInst;
using llvm::SwitchInst;
using llvm::SelectInst;
using llvm::ExtractElementInst;
using llvm::InsertElementInst;
using llvm::ShuffleVectorInst;
using llvm::ExtractValueInst;
using llvm::InsertValueInst;
using llvm::Function;
using llvm::BasicBlock;
using llvm::Instruction;
using llvm::Value;
using llvm::User;
using llvm::SmallPtrSet;

// ============================================================
// initModule
// ============================================================

void Analyzer::initModule(Module *M) {
  // 1) Populate struct type info from identified struct types
  for (auto *llst : M->getIdentifiedStructTypes()) {
    auto st = pool.getStructTyFromLLVM(llst);
    auto &existing = globalStructMap[st->getName()];
    if (existing.structTy) {
      // Replace opaque with complete
      if (existing.opaque() && !st->isOpaque()) {
        existing.structTy = st;
      }
    } else {
      globalStructMap[st->getName()] = StructInfo{st};
    }
  }

  // 2) Populate global variable info
  for (auto &gl : M->globals()) {
    if (gl.getName() == "stderr" || gl.getName() == "stdout") {
      auto ptri8 = pool.getPtrTy(pool.getPlainTy("i8"));
      auto ptrPtrien8 = pool.getPtrTy(ptri8);
      globalInfoMap[&gl] = GlobalValInfo(ptrPtrien8);
      continue;
    }

    auto pointeeTy = pool.fromLLVMTy(gl.getValueType());
    auto ptrTy = pool.getPtrTy(pointeeTy);
    globalInfoMap[&gl] = GlobalValInfo(ptrTy);

    if (gl.hasInitializer()) {
      auto *IV = gl.getInitializer();
      auto IT = pool.fromLLVMTy(IV->getType());
      globalInfoMap[&gl].updateGlobalTyCompat(IT);
      globalInfoMap.try_emplace(IV, GlobalValInfo(IT));
    }
  }
}

// ============================================================
// initFn
// ============================================================

void Analyzer::initFn(Function *F) {
  buildFnInfo(F);
  stat->fnCnt++;
  for (auto &B : *F) {
    initBlock(&B);
  }
}

// ============================================================
// initBlock
// ============================================================

void Analyzer::initBlock(BasicBlock *B) {
  auto *TI = B->getTerminator();
  for (auto i = 0u; i < TI->getNumSuccessors(); i++) {
    auto *S = TI->getSuccessor(i);
    blockInfoMap[B].outBlock.insert(S);
    blockInfoMap[S].inBlock.insert(B);
  }
  for (auto &I : *B) {
    initInst(&I);
  }
}

// ============================================================
// initInst
// ============================================================

void Analyzer::initInst(Instruction *I) {
  stat->instCnt++;
  auto &instInfo = instInfoMap[I];

  if (auto *CB = dyn_cast<llvm::CallBase>(I)) {
    if (!CB->isIndirectCall()) {
      auto *CF = CB->getCalledFunction();
      globalInfoMap[CF].fnList.insert(I->getFunction());
    }
  } else if (auto *GI = dyn_cast<GetElementPtrInst>(I)) {
    auto *P = GI->getPointerOperand();
    auto *T = GI->getSourceElementType();
    if (!T->isPointerTy()) {
      instInfo.addValTy(P, pool.getPtrTy(pool.fromLLVMTy(T)));
    }
  } else if (auto *AI = dyn_cast<AllocaInst>(I)) {
    auto *T = AI->getAllocatedType();
    if (!T->isPointerTy()) {
      instInfo.addValTy(AI, pool.getPtrTy(pool.fromLLVMTy(T)));
    }
  }

  if (I->isDebugOrPseudoInst()) {
    if (auto *DI = dyn_cast<llvm::DbgDeclareInst>(I)) {
      auto *T = DI->getAddress()->getType();
      instInfo.addValTy(DI->getAddress(), pool.fromLLVMTy(T));
    }
  } else {
    if (!I->getType()->isVoidTy()) {
      instInfo.addValTy(I, pool.fromLLVMTy(I->getType()));
    }
    for (auto i = 0u; i < I->getNumOperands(); i++) {
      auto *V = I->getOperand(i);
      auto it = globalInfoMap.find(V);
      if (it != globalInfoMap.end()) {
        it->second.fnList.insert(I->getFunction());
      }
      instInfo.addValTy(V, pool.fromLLVMTy(V->getType()));
    }
  }
}

// ============================================================
// buildFnInfo
// ============================================================

void Analyzer::buildFnInfo(Function *F) {
  auto FT = pool.getFnTy(F);
  if (clib.hasCompatFn(FT)) {
    auto newRet = clib.getRetTy(FT);
    auto newFT = pool.replaceFnRetTy(FT, newRet);
    if (newFT != FT) {
      FT = newFT;
    }
    for (auto i = 0u; i < FT->getArgCnt(); i++) {
      auto newArg = clib.getArgTy(FT, i);
      auto newerFT = pool.replaceFnArgTy(FT, newArg, i);
      if (newerFT != FT) {
        FT = newerFT;
      }
    }
  }

  if (F->getName() == "main" && FT->getArgCnt() == 2) {
    auto pptri8 = pool.getPtrTy(pool.getPtrTy(pool.getPlainTy("i8")));
    auto newFT = pool.replaceFnArgTy(FT, pptri8, 1);
    if (newFT != FT) {
      FT = newFT;
    }
  }

  errs() << ">> Build Function: " << F->getName() << " -> " << FT->toString() << "\n";

  globalInfoMap[F].globalTy = pool.getPtrTy(FT);
  globalInfoMap[F].fnList.insert(F);
}

// ============================================================
// updateValTyInInst / updateNestTyInInst / updateFromGlobal
// ============================================================

bool Analyzer::updateValTyInInst(Instruction *I, Value *V, const PType *T) {
  return instInfoMap[I].updateValTyCompat(V, T);
}

bool Analyzer::updateNestTyInInst(Instruction *I, Value *V, const PType *T) {
  return instInfoMap[I].updateValNestTyCompat(V, T, pool);
}

bool Analyzer::updateFromGlobal(Instruction *I, Value *V) {
  auto it = globalInfoMap.find(V);
  if (it == globalInfoMap.end()) return false;

  auto &GI = it->second;
  auto &II = instInfoMap[I];
  auto GT = GI.globalTy;
  auto IT = II.getValTy(V);

  if (IT == nullptr) {
    II.addValTy(V, GT);
    return true;
  }
  if (IT->getNestTy()->compatWith(*GT->getNestTy()) &&
      !IT->getNestTy()->complete()) {
    auto newTy = pool.replaceNestTy(IT, GT->getNestTy());
    if (newTy != IT) {
      II.addValTy(V, GT);
      return true;
    }
  }
  return false;
}

// ============================================================
// visitAggType / visitGEPType
// ============================================================

bool Analyzer::visitAggType(Instruction *I, const PType *T, Value *V,
                             size_t index) {
  bool ret = false;
  size_t numIndices = 0;
  size_t structIdx = 0;

  if (auto *II = dyn_cast<llvm::InsertValueInst>(I)) {
    numIndices = II->getNumIndices();
    if (index < numIndices) {
      structIdx = II->getIndices()[index];
    }
  } else if (auto *EI = dyn_cast<llvm::ExtractValueInst>(I)) {
    numIndices = EI->getNumIndices();
    if (index < numIndices) {
      structIdx = EI->getIndices()[index];
    }
  }

  if (index < numIndices) {
    ret |= visitAggType(I, T->getNestTy(structIdx), V, index + 1);
  }
  if (index >= numIndices || numIndices == 0) {
    // Base case: consumed all indices; propagate type between the
    // aggregate element at this position and the inserted/extracted value.
    ret |= updateNestTyInInst(I, V, this->getValTy(I, V));
  }
  return ret;
}

bool Analyzer::visitGEPType(GetElementPtrInst *I, const PType *T, Value *V,
                             size_t index) {
  bool ret = false;
  if (T == nullptr) return false;

  if (index == I->getNumIndices()) {
    ret |= updateNestTyInInst(I, V, T);
    return ret;
  }
  if (T->isStructTy()) {
    auto sIdx =
        cast<llvm::ConstantInt>(I->getOperand(index + 1))->getZExtValue();
    ret |= visitGEPType(I, T->getNestTy(sIdx), V, index + 1);
  } else {
    ret |= visitGEPType(I, T->getNestTy(), V, index + 1);
  }
  if (index == I->getNumIndices() - 1) {
    auto nested = this->getValTy(I, V)->getNestTy();
    auto newT = pool.replaceNestTy(T, nested);
    if (newT != T) {
      ret |= updateNestTyInInst(I, V, newT);
    }
  }
  return ret;
}

// ============================================================
// visitReturnInst
// ============================================================

bool Analyzer::visitReturnInst(ReturnInst *I) {
  bool ret = false;
  auto *val = I->getReturnValue();
  if (val != nullptr) {
    auto &FP = globalInfoMap[I->getFunction()];
    auto *FT = FP.getFnTy();
    ret |= updateValTyInInst(I, val, FT->getRetTy());
    FP.updateFnRetTyCompat(this->getValTy(I, val), pool);
  }
  return ret;
}

// ============================================================
// visitCallBase
// ============================================================

bool Analyzer::visitCallBase(llvm::CallBase *CB) {
  bool ret = false;

  auto *F = CB->getCalledFunction();
  if (F != nullptr) {
    auto &FP = globalInfoMap[F];
    auto *FT = FP.getFnTy();

    for (auto i = 0u; i < FT->getArgCnt(); i++) {
      auto *AT = FT->getArgTy(i);
      auto *CV = CB->getArgOperand(i);
      ret |= updateValTyInInst(CB, CV, AT);
      FP.updateFnArgTyCompat(getValTy(CB, CV), i, pool);
    }
    if (!CB->getType()->isVoidTy()) {
      ret |= updateValTyInInst(CB, CB, FT->getRetTy());
      FP.updateFnRetTyCompat(getValTy(CB, CB), pool);
    }
  }
  return ret;
}

// ============================================================
// visitExtractElementInst
// ============================================================

bool Analyzer::visitExtractElementInst(llvm::ExtractElementInst *I) {
  bool ret = false;
  auto *res = static_cast<Value *>(I);
  auto *val = I->getVectorOperand();
  ret |= updateValTyInInst(I, val, getValTy(I, res));
  ret |= updateValTyInInst(I, res, getValTy(I, val));
  return ret;
}

// ============================================================
// visitInsertElementInst
// ============================================================

bool Analyzer::visitInsertElementInst(llvm::InsertElementInst *I) {
  bool ret = false;
  auto *res = static_cast<Value *>(I);
  auto *val = I->getOperand(0);
  auto *elt = I->getOperand(1);
  ret |= updateValTyInInst(I, val, getValTy(I, elt));
  ret |= updateValTyInInst(I, val, getValTy(I, res));
  const auto *valTy = getValTy(I, val);
  ret |= updateValTyInInst(I, elt, valTy);
  ret |= updateValTyInInst(I, res, valTy);
  return ret;
}

// ============================================================
// visitShuffleVectorInst
// ============================================================

bool Analyzer::visitShuffleVectorInst(llvm::ShuffleVectorInst *I) {
  bool ret = false;
  auto *res = static_cast<Value *>(I);
  auto *v1 = I->getOperand(0);
  auto *v2 = I->getOperand(1);
  ret |= updateValTyInInst(I, res, getValTy(I, v1));
  ret |= updateValTyInInst(I, res, getValTy(I, v2));
  const auto *resTy = getValTy(I, res);
  ret |= updateValTyInInst(I, v1, resTy);
  ret |= updateValTyInInst(I, v2, resTy);
  return ret;
}

// ============================================================
// visitInsertValueInst
// ============================================================

bool Analyzer::visitInsertValueInst(llvm::InsertValueInst *I) {
  bool ret = false;
  auto *res = static_cast<Value *>(I);
  auto *val = I->getAggregateOperand();
  auto *elt = I->getInsertedValueOperand();
  ret |= visitAggType(I, getValTy(I, val), elt, 0);
  ret |= updateValTyInInst(I, res, getValTy(I, elt));
  ret |= updateValTyInInst(I, elt, getValTy(I, res));
  return ret;
}

// ============================================================
// visitExtractValueInst
// ============================================================

bool Analyzer::visitExtractValueInst(llvm::ExtractValueInst *I) {
  auto *res = static_cast<Value *>(I);
  auto *val = I->getAggregateOperand();
  return visitAggType(I, getValTy(I, val), res, 0);
}

// ============================================================
// visitLoadInst
// ============================================================

bool Analyzer::visitLoadInst(LoadInst *I) {
  bool ret = false;
  auto *res = static_cast<Value *>(I);
  auto *ptr = I->getPointerOperand();
  ret |= updateNestTyInInst(I, ptr, getValTy(I, res));
  ret |= updateValTyInInst(I, res, getValTy(I, ptr)->getNestTy());
  return ret;
}

// ============================================================
// visitStoreInst
// ============================================================

bool Analyzer::visitStoreInst(StoreInst *I) {
  bool ret = false;
  auto *val = I->getValueOperand();
  auto *ptr = I->getPointerOperand();
  ret |= updateNestTyInInst(I, ptr, getValTy(I, val));
  ret |= updateValTyInInst(I, val, getValTy(I, ptr)->getNestTy());
  return ret;
}

// ============================================================
// visitAtomicCmpXchgInst
// ============================================================

bool Analyzer::visitAtomicCmpXchgInst(llvm::AtomicCmpXchgInst *I) {
  bool ret = false;
  auto *ptr = I->getPointerOperand();
  auto *cmpVal = I->getCompareOperand();
  auto *newVal = I->getNewValOperand();
  ret |= updateNestTyInInst(I, ptr, getValTy(I, cmpVal));
  ret |= updateNestTyInInst(I, ptr, getValTy(I, newVal));
  const auto *nestTy = getValTy(I, ptr)->getNestTy();
  ret |= updateValTyInInst(I, cmpVal, nestTy);
  ret |= updateValTyInInst(I, newVal, nestTy);
  return ret;
}

// ============================================================
// visitAtomicRWMInst
// ============================================================

bool Analyzer::visitAtomicRWMInst(llvm::AtomicRMWInst *I) {
  bool ret = false;
  auto *val = I->getValOperand();
  auto *ptr = I->getPointerOperand();
  ret |= updateNestTyInInst(I, ptr, getValTy(I, val));
  ret |= updateValTyInInst(I, val, getValTy(I, ptr)->getNestTy());
  return ret;
}

// ============================================================
// visitGetElementPtrInst
// ============================================================

bool Analyzer::visitGetElementPtrInst(GetElementPtrInst *I) {
  bool ret = false;
  auto *res = static_cast<Value *>(I);
  auto *ptr = I->getPointerOperand();
  if (I->getNumIndices() == 1) {
    ret |= updateValTyInInst(I, ptr, getValTy(I, res));
    ret |= updateValTyInInst(I, res, getValTy(I, ptr));
  } else {
    ret |= visitGEPType(I, getValTy(I, ptr)->getNestTy(), res, 1);
  }
  return ret;
}

// ============================================================
// visitICmpInst
// ============================================================

bool Analyzer::visitICmpInst(llvm::ICmpInst *I) {
  bool ret = false;
  auto *op1 = I->getOperand(0);
  auto *op2 = I->getOperand(1);
  ret |= updateValTyInInst(I, op1, getValTy(I, op2));
  ret |= updateValTyInInst(I, op2, getValTy(I, op1));
  return ret;
}

// ============================================================
// visitPHINode
// ============================================================

bool Analyzer::visitPHINode(PHINode *I) {
  bool ret = false;
  auto *res = static_cast<Value *>(I);
  for (auto i = 0u; i < I->getNumIncomingValues(); i++) {
    auto *val = I->getIncomingValue(i);
    ret |= updateValTyInInst(I, res, getValTy(I, val));
  }
  const auto *resTy = getValTy(I, res);
  for (auto i = 0u; i < I->getNumIncomingValues(); i++) {
    auto *val = I->getIncomingValue(i);
    ret |= updateValTyInInst(I, val, resTy);
  }
  return ret;
}

// ============================================================
// visitSelectInst
// ============================================================

bool Analyzer::visitSelectInst(SelectInst *I) {
  bool ret = false;
  auto *res = static_cast<Value *>(I);
  auto *val1 = I->getTrueValue();
  auto *val2 = I->getFalseValue();
  ret |= updateValTyInInst(I, res, getValTy(I, val1));
  ret |= updateValTyInInst(I, res, getValTy(I, val2));
  const auto *resTy = getValTy(I, res);
  ret |= updateValTyInInst(I, val1, resTy);
  ret |= updateValTyInInst(I, val2, resTy);
  return ret;
}

// ============================================================
// visitInst dispatcher
// ============================================================

bool Analyzer::visitInst(Instruction *I) {
  bool ret = false;
  auto &II = instInfoMap[I];
  for (auto &VT : II) {
    ret |= updateFromGlobal(I, VT.V);
  }

  if (I->isDebugOrPseudoInst()) {
    return false;
  }

  if (isa<ReturnInst>(I)) {
    ret |= visitReturnInst(cast<ReturnInst>(I));
  } else if (isa<CallInst>(I) || isa<InvokeInst>(I)) {
    ret |= visitCallBase(cast<llvm::CallBase>(I));
  } else if (isa<llvm::ExtractElementInst>(I)) {
    ret |= visitExtractElementInst(cast<llvm::ExtractElementInst>(I));
  } else if (isa<llvm::InsertElementInst>(I)) {
    ret |= visitInsertElementInst(cast<llvm::InsertElementInst>(I));
  } else if (isa<llvm::ShuffleVectorInst>(I)) {
    ret |= visitShuffleVectorInst(cast<llvm::ShuffleVectorInst>(I));
  } else if (isa<llvm::ExtractValueInst>(I)) {
    ret |= visitExtractValueInst(cast<llvm::ExtractValueInst>(I));
  } else if (isa<llvm::InsertValueInst>(I)) {
    ret |= visitInsertValueInst(cast<llvm::InsertValueInst>(I));
  } else if (isa<LoadInst>(I)) {
    ret |= visitLoadInst(cast<LoadInst>(I));
  } else if (isa<StoreInst>(I)) {
    ret |= visitStoreInst(cast<StoreInst>(I));
  } else if (isa<llvm::AtomicCmpXchgInst>(I)) {
    ret |= visitAtomicCmpXchgInst(cast<llvm::AtomicCmpXchgInst>(I));
  } else if (isa<llvm::AtomicRMWInst>(I)) {
    ret |= visitAtomicRWMInst(cast<llvm::AtomicRMWInst>(I));
  } else if (isa<GetElementPtrInst>(I)) {
    ret |= visitGetElementPtrInst(cast<GetElementPtrInst>(I));
  } else if (isa<llvm::ICmpInst>(I)) {
    ret |= visitICmpInst(cast<llvm::ICmpInst>(I));
  } else if (isa<PHINode>(I)) {
    ret |= visitPHINode(cast<PHINode>(I));
  } else if (isa<SelectInst>(I)) {
    ret |= visitSelectInst(cast<SelectInst>(I));
  }

  return ret;
}

// ============================================================
// visitModule (main entry)
// ============================================================

void Analyzer::visitModule(Module *M) {
  // First pass: init everything
  for (auto &F : *M) {
    // Build type info for all functions (including declarations for callers)
    buildFnInfo(const_cast<Function *>(&F));
    if (F.isDeclaration()) continue;
    initFn(&F);
    fnWorkList.push(&F);
  }

  while (!fnWorkList.empty()) {
    while (!fnWorkList.empty()) {
      auto *F = fnWorkList.pop();
      visitFn(F);
    }
    for (auto &entry : globalInfoMap) {
      auto &GI = entry.second;
      if (GI.changed) {
        GI.changed = false;
        for (auto *F : GI.fnList) {
          fnWorkList.push(F);
        }
      }
    }
  }
}

// ============================================================
// visitFn - optimized: only push entry block into worklist
// ============================================================

void Analyzer::visitFn(Function *F) {
  if (F->isDeclaration()) return;

  auto *FTimer = new llvm::Timer(F->getName(),
      "Fn \"" + F->getName().str() + "\" Analysis Timing",
      stat->fnTimerGroup);
  FTimer->startTimer();

  errs() << "-> Function: " << F->getName() << "\n";
  debug = F->getName() == "----";

  auto &FI = fnInfoMap[F];
  auto *FT = globalInfoMap[F].getFnTy();
  for (auto i = 0u; i < FT->getArgCnt(); i++) {
    auto *A = F->getArg(i);
    auto *T = FT->getArgTy(i);
    FI.updateEntryValTy(A, T);
  }
  FI.blockWorkList.push(&F->front());

  while (!FI.blockWorkList.empty()) {
    bool changed = false;
    while (!FI.blockWorkList.empty()) {
      auto *B = FI.blockWorkList.pop();
      changed |= visitBlock(B);
    }
    if (changed) {
      changed = false;
      // Re-add entry block to continue convergence
      FI.blockWorkList.push(&F->front());
      for (auto &B : *F) {
        if (blockInfoMap[&B].isRetBlock()) {
          FI.updateEntryValTyCompat(blockInfoMap[&B]);
        }
      }
    }
  }

  for (auto &entry : FI.entryValTyMap) {
    auto *V = entry.first;
    auto *T = entry.second;
    for (auto i = 0u; i < FT->getElementCnt(); i++) {
      auto *A = F->getArg(i);
      if (A == V) {
        globalInfoMap[F].updateFnArgTyCompat(T, i, pool);
      }
    }
  }

  FTimer->stopTimer();
}

// ============================================================
// visitBlock
// ============================================================

bool Analyzer::visitBlock(BasicBlock *B) {
  auto &BI = blockInfoMap[B];
  auto *F = B->getParent();
  if (BI.isEntryBlock()) {
    if (debug) {
      errs() << ">> Entry block get function arguments\n";
    }
    for (auto &entry : fnInfoMap[F].entryValTyMap) {
      auto *V = entry.first;
      auto *T = entry.second;
      BI.updateFlowValTyCompat(V, T);
      if (debug) {
        errs() << "  ";
        V->printAsOperand(errs(), false);
        errs() << ": " << T->toString() << "\n";
      }
    }
  } else {
    for (auto *IB : BI.inBlock) {
      for (auto &entry : blockInfoMap[IB].flowValTyMap) {
        auto *V = entry.first;
        auto *T = entry.second;
        BI.updateFlowValTyCompat(V, T);
      }
    }
  }

  if (debug) {
    errs() << "\n-> Enter BasicBlock: ";
    B->printAsOperand(errs(), false);
    errs() << "\n";
    for (auto &entry : BI.flowValTyMap) {
      auto *V = entry.first;
      errs() << "  ";
      V->printAsOperand(errs(), false);
      errs() << ": " << entry.second->toString() << "\n";
    }
  }

  bool changed = false;
  for (auto &I : *B) {
    changed |= visitInst(&I);
  }

  return changed;
}

// ============================================================
// Public getters
// ============================================================

const PType *Analyzer::getValTy(Instruction *I, Value *V) const {
  auto &II = instInfoMap.at(I);
  auto *IVT = II.getValTy(V);
  if (IVT == nullptr) {
    return this->getGlobalTy(V);
  } else {
    return IVT;
  }
  return nullptr;
}

const PStructTy *Analyzer::getGlobalStructTy(string name) const {
  auto it = globalStructMap.find(name);
  if (it != globalStructMap.end()) {
    return PType::cast<PStructTy>(it->second.structTy);
  }
  return nullptr;
}

const PType *Analyzer::getGlobalTy(Value *V) const {
  auto it = globalInfoMap.find(V);
  if (it != globalInfoMap.end()) {
    return it->second.globalTy;
  }
  return nullptr;
}

const PFnTy *Analyzer::getFnTy(Function *F) const {
  auto it = globalInfoMap.find(F);
  if (it != globalInfoMap.end()) {
    return it->second.getFnTy();
  }
  return nullptr;
}

}