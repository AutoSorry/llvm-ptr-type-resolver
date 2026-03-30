#include "Analyzer.h"

namespace ptr {

PType *Analyzer::getValTy(Instruction *I, Value *V) {
  auto &II = instInfoMap[I];
  return II.getValTy(V);
}

void Analyzer::buildFnInfo(Function *F) {
  auto FT = make_unique<PFnTy>(F);
  if (clib.hasCompatFn(FT.get())) {
    FT->updateRetTy(clib.getRetTy(FT.get()));
    for (auto i = 0u; i < FT->getArgCnt(); i++) {
      FT->updateArgTy(clib.getArgTy(FT.get(), i), i);
    }
  }

  if (F->getName() == "main" && FT->getArgCnt() == 2) {
    auto pptri8 = make_unique<PPtrTy>(make_unique<PPtrTy>(make_unique<PPlainTy>("i8")));
    FT->updateArgTy(pptri8.get(), 1);
  }

  errs() << ">> Build Function: " << F->getName() << " -> " << FT->toString() << "\n";

  globalInfoMap[F].globalTy = make_unique<PPtrTy>(std::move(FT));
  globalInfoMap[F].fnList.insert(F);
}

void Analyzer::initModule(Module *M) {
  for (auto llst : M->getIdentifiedStructTypes()) {
    StructInfo SI;
    SI.structTy = PType::fromLLVMTy(llst);
    auto it = globalStructMap.find(SI.name());
    if (it != globalStructMap.end()) {
      if (it->second.opaque()) {
        it->second = std::move(SI);
      }
    } else {
      globalStructMap[SI.name()] = std::move(SI);
    }
  }

  for (auto &gl : M->globals()) {
    if (gl.getName() == "stderr" || gl.getName() == "stdout") {
      auto ptri8 = make_unique<PPtrTy>(make_unique<PPlainTy>("i8"));
      globalInfoMap[&gl].globalTy = make_unique<PPtrTy>(std::move(ptri8));
      continue;
    }

    auto pointeeTy = PType::fromLLVMTy(gl.getValueType());
    globalInfoMap[&gl].globalTy = make_unique<PPtrTy>(std::move(pointeeTy));
    if (gl.hasInitializer()) {
      auto IV = gl.getInitializer();
      auto IT = PType::fromLLVMTy(IV->getType());
      globalInfoMap[&gl].updateNestTyCompat(IT.get());
      globalInfoMap.try_emplace(IV, GlobalValInfo(IT.get()));
    }
  }

  for (auto &F : *M) {
    initFn(&F);
  }
}

void Analyzer::initFn(Function *F) {
  buildFnInfo(F);
  stat->fnCnt++;
  for (auto &B : *F) {
    initBlock(&B);
  }
}

void Analyzer::initBlock(BasicBlock *B) {
  auto TI = B->getTerminator();
  for (auto i = 0u; i < TI->getNumSuccessors(); i++) {
    auto S = TI->getSuccessor(i);
    blockInfoMap[B].outBlock.insert(S);
    blockInfoMap[S].inBlock.insert(B);
  }
  for (auto &I : *B) {
    initInst(&I);
  }
}

void Analyzer::initInst(Instruction *I) {
  stat->instCnt++;
  auto &instInfo = instInfoMap[I];

  if (auto CB = llvm::dyn_cast<llvm::CallBase>(I)) {
    if (!CB->isIndirectCall()) {
      auto CF = CB->getCalledFunction();
      globalInfoMap[CF].fnList.insert(I->getFunction());
    }
  } else if (auto GI = llvm::dyn_cast<llvm::GetElementPtrInst>(I)) {
    auto P = GI->getPointerOperand();
    auto T = GI->getSourceElementType();
    if (!T->isPointerTy()) {
      instInfo.addValTy(P, make_unique<PPtrTy>(PType::fromLLVMTy(T)));
    }
  } else if (auto AI = llvm::dyn_cast<llvm::AllocaInst>(I)) {
    auto T = AI->getAllocatedType();
    if (!T->isPointerTy()) {
      instInfo.addValTy(AI, make_unique<PPtrTy>(PType::fromLLVMTy(T)));
    }
  }

  if (I->isDebugOrPseudoInst()) {
    if (auto DI = llvm::dyn_cast<llvm::DbgDeclareInst>(I)) {
      auto T = DI->getAddress()->getType();
      instInfo.addValTy(DI->getAddress(), PType::fromLLVMTy(T));
    }
  } else {
    if (!I->getType()->isVoidTy()) {
      instInfo.addValTy(I, PType::fromLLVMTy(I->getType()));
    }
    for (auto i = 0u; i < I->getNumOperands(); i++) {
      auto V = I->getOperand(i);
      auto it = globalInfoMap.find(V);
      if (it != globalInfoMap.end()) {
        it->second.fnList.insert(I->getFunction());
      }
      instInfo.addValTy(V, PType::fromLLVMTy(V->getType()));
    }  
  }
}

void Analyzer::visitModule(Module *M) {
  for (auto &F : *M) {
    if (!F.isDeclaration()) {
      fnWorkList.push(&F);
    }
  }
  while (!fnWorkList.empty()) {
    while (!fnWorkList.empty()) {
      auto F = fnWorkList.pop();
      visitFn(F);
    }
    for (auto &entry : globalInfoMap) {
      auto &GI = entry.second;
      if (GI.changed) {
        GI.changed = false;
        for (auto F : GI.fnList) {
          fnWorkList.push(F);
        }
      }
    }
  }
}

void Analyzer::addBlockList(Function *F, BasicBlock *B) {
  auto &FI = fnInfoMap[F];
  FI.blockWorkList.push(B);
  for (auto NB : blockInfoMap[B].outBlock) {
    if (!FI.blockWorkList.contains(NB)) {
      addBlockList(F, NB);
    }
  }
}

void Analyzer::visitFn(Function *F) {
  if (F->isDeclaration()) {
    return;
  }

  auto FTimer = new llvm::Timer(F->getName(), "Fn \"" + F->getName().str() + "\" Analysis Timing", stat->fnTimerGroup);
  FTimer->startTimer();

  errs() << "-> Function: " << F->getName() << "\n";
  debug = F->getName() == "----";

  auto &FI = fnInfoMap[F];
  auto FT = globalInfoMap[F].getFnTy();
  for (auto i = 0u; i < FT->getArgCnt(); i++) {
    auto A = F->getArg(i);
    auto T = FT->getArgTy(i);
    FI.updateEntryValTy(A, T);
  }
  bool changed = false;
  
  addBlockList(F, &F->front());

  while (!FI.blockWorkList.empty()) {
    // errs() << "-> Now worklist: ";
    // for (auto BP : FI.blockWorkList) {
    //   BP->printAsOperand(errs(), false);
    //   errs() << " ";
    // }
    // errs() << "\n";
    while (!FI.blockWorkList.empty()) {
      auto B = FI.blockWorkList.pop();
      changed |= visitBlock(B);
    }
    if (changed) {
      changed = false;
      addBlockList(F, &F->front());
      for (auto &B : *F) {
        if (blockInfoMap[&B].isRetBlock()) {
          FI.updateEntryValTyCompat(blockInfoMap[&B]);
        }
      }
    }
  }

  for (auto &entry : FI.entryValTyMap) {
    auto V = entry.first;
    auto &T = entry.second;

    for (auto i = 0u; i < FT->getElementCnt(); i++) {
      auto A = F->getArg(i);
      if (A == V) {
        globalInfoMap[F].updateFnArgTyCompat(T.get(), i);
      }
    }
  }

  FTimer->stopTimer();
}

bool Analyzer::visitBlock(BasicBlock *B) {
  auto &BI = blockInfoMap[B];
  auto F = B->getParent();
  if (BI.isEntryBlock()) {
    if (debug) {
      errs() << ">> Entry block get function arguments\n";
    }

    for (auto &entry : fnInfoMap[F].entryValTyMap) {
      auto V = entry.first;
      auto &T = entry.second;
      BI.updateFlowValTyCompat(V, T.get());

      if (debug) {
        errs() << "  ";
        V->printAsOperand(errs(), false);
        errs() << ": " << T->toString() << "\n";
      }
    }
  } else {
    for (auto IB : BI.inBlock) {
      for (auto &entry : blockInfoMap[IB].flowValTyMap) {
        auto V = entry.first;
        auto &T = entry.second;
        BI.updateFlowValTyCompat(V, T.get());
      }
    }
  }

  if (debug) {
    errs() << "\n-> Enter BasicBlock: ";
    B->printAsOperand(errs(), false);
    errs() << "\n\n>> Show flow value and type";
    for (auto &entry : BI.flowValTyMap) {
      auto V = entry.first;
      auto &T = entry.second;
      errs() << "  ";
      V->printAsOperand(errs(), false);
      errs() << ": " << T->toString() << "\n";
    }
  }

  bool changed = false;
  for (auto &I : *B) {
    changed |= visitInst(&I);
  }
  auto &TII = instInfoMap[B->getTerminator()];
  for (auto P = TII.begin(); P != TII.end(); P++) {
    BI.updateFlowValTy(P->V, P->T.get());
  }
  if (changed) {
    B->printAsOperand(errs(), false);
    errs() << "\n";

    for (auto OB : BI.outBlock) {
      fnInfoMap[F].blockWorkList.push(OB);
    }
  }

  // errs() << (changed ? "\n>> Block changed\n" : "\n>> Block not changed\n");

  return changed;
}

bool Analyzer::visitInst(Instruction *I) {

  if (debug) {
    getchar();
    errs() << "\n-> Instruction: " << *I << "\n";
    errs() << ">> Input to continue.\n";
  }

  errs().flush();

  auto &BI = blockInfoMap[I->getParent()];
  auto &II = instInfoMap[I];
  bool changed = false;

  if (debug) {
    errs() << "Get flow type...\n";
  }

  for (auto P = II.begin(); P != II.end(); P++) {
    auto flowValTy = BI.getFlowValTy(P->V);
    if (flowValTy != nullptr) {

      if (debug) {
        errs() << "  Update ";
        P->V->printAsOperand(errs(), false);
        errs() << " (Previous type: " << getValTy(I, P->V)->toString();
        errs() << ") with flow type: " << flowValTy->toString() << "\n";
      }
      
      bool flew = II.updateValTyCompat(P->V, flowValTy);

      if (debug) {
        errs() << "  Update to: " << getValTy(I, P->V)->toString() << "\n";
        errs() << (flew ? ">> Changed by flow\n" : ">> Not changed by flow\n");
      }
      
      changed |= flew;
    } else {
      if (debug) {
        errs() << "  Update ";
        P->V->printAsOperand(errs(), false);
        errs() << " (Previous type: " << getValTy(I, P->V)->toString();
        errs() << ")\n";
      }
    }
  }

  if (I->isDebugOrPseudoInst()) {
    return false;
  }

  for (auto i = 0u; i < I->getNumOperands(); i++) {
    changed |= updateFromGlobal(I, I->getOperand(i));
  }

  switch (I->getOpcode()) {
  case Instruction::Ret:
    changed |= visitReturnInst(llvm::cast<llvm::ReturnInst>(I)); break;
  case Instruction::Invoke:
  case Instruction::CallBr:
  case Instruction::Call:
    changed |= visitCallBase(llvm::cast<llvm::CallBase>(I)); break;
  case Instruction::ExtractElement:
    changed |= visitExtractElementInst(llvm::cast<llvm::ExtractElementInst>(I)); break;
  case Instruction::InsertElement:
    changed |= visitInsertElementInst(llvm::cast<llvm::InsertElementInst>(I)); break;
  case Instruction::ShuffleVector:
    changed |= visitShuffleVectorInst(llvm::cast<llvm::ShuffleVectorInst>(I)); break;
  case Instruction::ExtractValue:
    changed |= visitExtractValueInst(llvm::cast<llvm::ExtractValueInst>(I)); break;
  case Instruction::InsertValue:
    changed |= visitInsertValueInst(llvm::cast<llvm::InsertValueInst>(I)); break;
  case Instruction::Load:
    changed |= visitLoadInst(llvm::cast<llvm::LoadInst>(I)); break;
  case Instruction::Store:
    changed |= visitStoreInst(llvm::cast<llvm::StoreInst>(I)); break;
  case Instruction::AtomicCmpXchg:
    changed |= visitAtomicCmpXchgInst(llvm::cast<llvm::AtomicCmpXchgInst>(I)); break;
  case Instruction::AtomicRMW:
    changed |= visitAtomicRWMInst(llvm::cast<llvm::AtomicRMWInst>(I)); break;
  case Instruction::GetElementPtr:
    changed |= visitGetElementPtrInst(llvm::cast<llvm::GetElementPtrInst>(I)); break;
  case Instruction::ICmp:
    changed |= visitICmpInst(llvm::cast<llvm::ICmpInst>(I)); break;
  case Instruction::PHI:
    changed |= visitPHINode(llvm::cast<llvm::PHINode>(I)); break;
  case Instruction::Select:
    changed |= visitSelectInst(llvm::cast<llvm::SelectInst>(I)); break;
  default:
    break;
  }

  if (debug) {
    errs() << (changed ? "\n>> Instruction changed\n" : "\n>> Instruction not changed\n");
  }

  for (auto P = II.begin(); P != II.end(); P++) {
    BI.updateFlowValTy(P->V, P->T.get());
  }

  return changed;
}

bool Analyzer::updateFromGlobal(Instruction *I, Value *V) {
  bool changed = false;
  auto &II = instInfoMap[I];

  auto it1 = globalInfoMap.find(V);
  if (it1 != globalInfoMap.end()) {

    changed |= II.updateValTyCompat(V, it1->second.globalTy.get());
    
    if (debug) {
      errs() << ">> Global value ";
      V->printAsOperand(errs(), false);
      errs() << " with global type " << it1->second.globalTy->toString() << "\n";
      errs() << "  local type to " << II.getValTy(V)->toString() << "\n";
    }
  }

  return changed;
}

bool Analyzer::updateValTyInInst(Instruction *I, Value *V, const PType *T) {
  if (T->isUkTy()) {
    return false;
  }

  if (debug) {
    errs() << "Value to update: ";
    V->printAsOperand(errs(), false);
    errs() << "\n  Previous type: " << getValTy(I, V)->toString() << "\n";
    errs() << "  Update with type: " << T->toString() << "\n";
  } 

  bool changed = false;
  auto &II = instInfoMap[I];

  auto it1 = globalInfoMap.find(V);

  auto &BI = blockInfoMap[I->getParent()];
  auto it2 = BI.flowValTyMap.find(V);
  if (it2 != BI.flowValTyMap.end()) {
    changed |= II.updateValTyCompat(V, it2->second.get());
  }

  changed |= II.updateValTyCompat(V, T);

  auto NT = II.getValTy(V);
  if (it1 != globalInfoMap.end()) {
    it1->second.updateGlobalTyCompat(NT);
  }
  BI.updateFlowValTy(V, NT);

  if (debug) {
    errs() << "  Update to: " << getValTy(I, V)->toString() << "\n";
    errs() << (changed ? ">> Changed\n" : ">> Not changed\n");
  }

  return changed;
}

bool Analyzer::updateNestTyInInst(Instruction *I, Value *V, const PType *T) {
  bool changed = false;
  auto &II = instInfoMap[I];

  if (debug) {
    errs() << "Value to update: ";
    V->printAsOperand(errs(), false);
    errs() << "\n  Previous type: " << getValTy(I, V)->toString() << "\n";
    errs() << "  Update with nest type: " << T->toString() << "\n";
  }

  auto it1 = globalInfoMap.find(V);

  auto &BI = blockInfoMap[I->getParent()];
  auto it2 = BI.flowValTyMap.find(V);
  if (it2 != BI.flowValTyMap.end()) {
    changed |= II.updateValTyCompat(V, it2->second.get());
  }

  auto OT = II.getValTy(V);
  bool isNamedStruct = false;
  if (OT->isStructTy()) {
    auto ST = PType::cast<PStructTy>(OT);
    isNamedStruct = ST->hasName();
    if (isNamedStruct) {
      const auto GST = globalStructMap[ST->getName()].structTy.get();
      for (auto i = 0u; i < GST->getElementCnt(); i++) {
        auto eTy = GST->getNestTy(i);
        if (eTy->complete() && OT->getNestTy(i)->compatWith(*eTy)) {
          OT->updateNestTy(eTy, i);
        }
      }
    }
  }

  changed |= II.updateValNestTyCompat(V, T);

  auto NT = II.getValTy(V);
  if (it1 != globalInfoMap.end()) {
    it1->second.updateGlobalTyCompat(NT);
  }
  BI.updateFlowValTy(V, NT);

  if (isNamedStruct) {
    auto ST = PType::cast<PStructTy>(NT);
    auto &GST = globalStructMap[ST->getName()];
    for (auto i = 0u; i < ST->getElementCnt(); i++) {
      auto eTy = ST->getNestTy(i);
      GST.updateNestTyCompat(eTy, i);
    }
  }

  if (debug) {
    errs() << "  Update to: " << getValTy(I, V)->toString() << "\n";
    errs() << (changed ? ">> Changed\n" : ">> Not changed\n");
  }

  return changed;
}

bool Analyzer::visitAggType(Instruction *I, PType *T, Value *V, size_t index) {
  auto numIndices = 0u;
  if (I->getOpcode() == Instruction::InsertValue) {
    auto II = llvm::cast<llvm::InsertValueInst>(I);
    numIndices = II->getNumIndices();
  } else if (I->getOpcode() == Instruction::ExtractValue) {
    auto EI = llvm::cast<llvm::ExtractValueInst>(I);
    numIndices = EI->getNumIndices();
  }
  bool ret = false;
  if (index == numIndices) {
    ret |= updateValTyInInst(I, V, T);
    return ret;
  }
  if (T->isStructTy()) {
    int structIdx = 0;
    if (I->getOpcode() == Instruction::InsertValue) {
      auto II = llvm::cast<llvm::InsertValueInst>(I);
      structIdx = II->getIndices()[index];
    } else if (I->getOpcode() == Instruction::ExtractValue) {
      auto EI = llvm::cast<llvm::ExtractValueInst>(I);
      structIdx = EI->getIndices()[index];
    }
    ret |= visitAggType(I, T->getNestTy(structIdx), V, index + 1);
  } else {
    ret |= visitAggType(I, T->getNestTy(), V, index + 1);
  }
  if (index == numIndices - 1) {
    ret |= T->updateNestTy(this->getValTy(I, V));
  }
  return ret;
}

bool Analyzer::visitGEPType(llvm::GetElementPtrInst *I, PType *T, Value *V, size_t index) {
  bool ret = false;
  if (T == nullptr) {
    return false;
  }
  if (index == I->getNumIndices()) {
    ret |= updateNestTyInInst(I, V, T);
    return ret;
  }
  if (T->isStructTy()) {
    auto sIdx = llvm::cast<llvm::ConstantInt>(I->getOperand(index + 1))->getZExtValue();
    ret |= visitGEPType(I, T->getNestTy(sIdx), V, index + 1);
  } else {
    ret |= visitGEPType(I, T->getNestTy(), V, index + 1);
  }
  if (index == I->getNumIndices() - 1) {
    ret |= T->updateNestTy(this->getValTy(I, V)->getNestTy());
  }
  return ret;
}

bool Analyzer::visitReturnInst(llvm::ReturnInst *I) {
  bool ret = false;
  auto val = I->getReturnValue();
  if (val != nullptr) {
    auto &FP = globalInfoMap[I->getFunction()];
    auto FT = FP.getFnTy();
    ret |= updateValTyInInst(I, val, FT->getRetTy());
    FP.updateFnRetTyCompat(this->getValTy(I, val));
  }
  return ret;
}

bool Analyzer::visitCallBase(llvm::CallBase* CB) {
  bool ret = false;

  auto F = CB->getCalledFunction();
  if (F != nullptr) {
    auto &FP = globalInfoMap[F];

    PFnTy *FT = FP.getFnTy();

    for (auto i = 0u; i < FT->getArgCnt(); i++) {
      auto AT = FT->getArgTy(i);
      auto CV = CB->getArgOperand(i);
      ret |= updateValTyInInst(CB, CV, AT);
      FP.updateFnArgTyCompat(getValTy(CB, CV), i);
    }
    if (!CB->getType()->isVoidTy()) {
      ret |= updateValTyInInst(CB, CB, FT->getRetTy());
      FP.updateFnRetTyCompat(getValTy(CB, CB));
    }
  }
  return ret;
}

bool Analyzer::visitExtractElementInst(llvm::ExtractElementInst *I) {
  bool ret = false;
  auto res = static_cast<Value *>(I);
  auto val = I->getVectorOperand();
  ret |= updateValTyInInst(I, val, getValTy(I, res));
  ret |= updateValTyInInst(I, res, getValTy(I, val));
  return ret;
}

bool Analyzer::visitInsertElementInst(llvm::InsertElementInst *I) {
  bool ret = false;
  auto res = static_cast<Value *>(I);
  auto val = I->getOperand(0);
  auto elt = I->getOperand(1);
  ret |= updateValTyInInst(I, val, getValTy(I, elt));
  ret |= updateValTyInInst(I, val, getValTy(I, res));
  const auto valTy = getValTy(I, val);
  ret |= updateValTyInInst(I, elt, valTy);
  ret |= updateValTyInInst(I, res, valTy);
  return ret;
}

bool Analyzer::visitShuffleVectorInst(llvm::ShuffleVectorInst* I) {
  bool ret = false;
  auto res = static_cast<Value *>(I);
  auto v1 = I->getOperand(0);
  auto v2 = I->getOperand(1);
  ret |= updateValTyInInst(I, res, getValTy(I, v1));
  ret |= updateValTyInInst(I, res, getValTy(I, v2));
  const auto resTy = getValTy(I, res);
  ret |= updateValTyInInst(I, v1, resTy);
  ret |= updateValTyInInst(I, v2, resTy);
  return ret;
}

bool Analyzer::visitInsertValueInst(llvm::InsertValueInst *I) {
  bool ret = false;
  auto res = static_cast<Value *>(I);
  auto val = I->getAggregateOperand();
  auto elt = I->getInsertedValueOperand();
  ret |= visitAggType(I, getValTy(I, val), elt, 0);
  ret |= updateValTyInInst(I, res, getValTy(I, elt));
  ret |= updateValTyInInst(I, elt, getValTy(I, res));
  return ret;
}

bool Analyzer::visitExtractValueInst(llvm::ExtractValueInst* I) {
  auto res = static_cast<Value *>(I);
  auto val = I->getAggregateOperand();
  return visitAggType(I, getValTy(I, val), res, 0);
}

bool Analyzer::visitLoadInst(llvm::LoadInst* I) {
  bool ret = false;
  auto res = static_cast<Value *>(I);
  auto ptr = I->getPointerOperand();
  ret |= updateNestTyInInst(I, ptr, getValTy(I, res));
  ret |= updateValTyInInst(I, res, getValTy(I, ptr)->getNestTy());
  return ret;
}

bool Analyzer::visitStoreInst(llvm::StoreInst* I) {
  bool ret = false;
  auto val = I->getValueOperand();
  auto ptr = I->getPointerOperand();
  ret |= updateNestTyInInst(I, ptr, getValTy(I, val));
  ret |= updateValTyInInst(I, val, getValTy(I, ptr)->getNestTy());
  return ret;
}

bool Analyzer::visitAtomicCmpXchgInst(llvm::AtomicCmpXchgInst* I) {
  bool ret = false;
  auto ptr = I->getPointerOperand();
  auto cmpVal = I->getCompareOperand();
  auto newVal = I->getNewValOperand();
  ret |= updateNestTyInInst(I, ptr, getValTy(I, cmpVal));
  ret |= updateNestTyInInst(I, ptr, getValTy(I, newVal));
  const PType *nestTy = getValTy(I, ptr)->getNestTy();
  ret |= updateValTyInInst(I, cmpVal, nestTy);
  ret |= updateValTyInInst(I, newVal, nestTy);
  return ret;
}

bool Analyzer::visitAtomicRWMInst(llvm::AtomicRMWInst* I) {
  bool ret = false;
  auto val = I->getValOperand();
  auto ptr = I->getPointerOperand();
  ret |= updateNestTyInInst(I, ptr, getValTy(I, val));
  ret |= updateValTyInInst(I, val, getValTy(I, ptr)->getNestTy());
  return ret;
}

bool Analyzer::visitGetElementPtrInst(llvm::GetElementPtrInst* I) {
  bool ret = false;
  auto res = static_cast<Value *>(I);
  auto ptr = I->getPointerOperand();
  if (I->getNumIndices() == 1) {
    ret |= updateValTyInInst(I, ptr, getValTy(I, res));
    ret |= updateValTyInInst(I, res, getValTy(I, ptr));
  } else {
    ret |= visitGEPType(I, getValTy(I, ptr)->getNestTy(), res, 1);
  }
  return ret;
}

bool Analyzer::visitICmpInst(llvm::ICmpInst *I) {
  bool ret = false;
  auto op1 = I->getOperand(0);
  auto op2 = I->getOperand(1);
  ret |= updateValTyInInst(I, op1, getValTy(I, op2));
  ret |= updateValTyInInst(I, op2, getValTy(I, op1));
  return ret;
}

bool Analyzer::visitPHINode(llvm::PHINode* I) {
  bool ret = false;
  auto res = static_cast<Value *>(I);
  for (auto i = 0u; i < I->getNumIncomingValues(); i++) {
    auto val = I->getIncomingValue(i);
    ret |= updateValTyInInst(I, res, getValTy(I, val));
  }
  const PType *resTy = getValTy(I, res);
  for (auto i = 0u; i < I->getNumIncomingValues(); i++) {
    auto val = I->getIncomingValue(i);
    ret |= updateValTyInInst(I, val, resTy);
  }
  return ret;
}

bool Analyzer::visitSelectInst(llvm::SelectInst* I) {
  bool ret = false;
  auto res = static_cast<Value *>(I);
  auto val1 = I->getTrueValue();
  auto val2 = I->getFalseValue();
  ret |= updateValTyInInst(I, res, getValTy(I, val1));
  ret |= updateValTyInInst(I, res, getValTy(I, val2));
  const PType *resTy = getValTy(I, res);
  ret |= updateValTyInInst(I, val1, resTy);
  ret |= updateValTyInInst(I, val2, resTy);
  return ret;
}

const PType *Analyzer::getValTy(Instruction *I, Value *V) const {
  auto &II = instInfoMap.at(I);
  auto IVT = II.getValTy(V);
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
    return PType::cast<PStructTy>(it->second.structTy.get());
  }
  return nullptr;
}

const PType *Analyzer::getGlobalTy(Value *V) const {
  auto it = globalInfoMap.find(V);
  if (it != globalInfoMap.end()) {
    return it->second.globalTy.get();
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