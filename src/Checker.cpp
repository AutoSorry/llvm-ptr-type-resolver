#include "Checker.h"

namespace ptr {

void Checker::checkModule(Module *M) {
  for (auto &F : *M) {
    checkFn(&F);
  }
}

void Checker::checkFn(Function *F) {
  for (auto &B : *F) {
    checkBlock(&B);
  }
}

void Checker::checkBlock(BasicBlock *B) {
  for (auto &I : *B) {
    checkInst(&I);
  }
}

void Checker::checkInst(Instruction *I) {
  if (I->isDebugOrPseudoInst()) {
    if (auto DI = llvm::dyn_cast<llvm::DbgDeclareInst>(I)) {
      auto V = DI->getAddress();
      auto DV = DI->getVariable();

      if (DV != nullptr) {
        ST->src++;
        if (checkType(I, V, DV->getType())) {
          ST->correct++;
        }
      }
    }
  } else {
    if (I->getType()->isPointerTy()) {
      ST->ptrCnt++;
      if (AZ->getValTy(I, I)->complete()) {
        ST->detect++;
      }
    }
    for (auto i = 0u; i < I->getNumOperands(); i++) {
      auto V = I->getOperand(i);
      if (V->getType()->isPointerTy()) {
        ST->ptrCnt++;
        if (AZ->getValTy(I, V)->complete()) {
          ST->detect++;
        }
      }
    }
  }
}

string Checker::fromDIType(llvm::DIType *DT) {
  if (!DT) {
    return "i8";
  }

  if (auto DBT = llvm::dyn_cast<llvm::DIBasicType>(DT)) {
    auto encoding = DBT->getEncoding();
    switch (encoding) {
    case 0x02:
    case 0x05:
    case 0x06:
    case 0x07:
    case 0x08:
    case 0x10:
    case 0x11:
    case 0x12:
      return "i" + std::to_string(DBT->getSizeInBits());
    case 0x04:
      switch (DBT->getSizeInBits()) {
      case 32: return "float";
      case 64: return "double";
      default: break;
      }
    default:
      break;
    }
  }
  else if (auto DDT = llvm::dyn_cast<llvm::DIDerivedType>(DT)) {
    
    switch (DDT->getTag()) {
    case llvm::dwarf::DW_TAG_pointer_type:
    case llvm::dwarf::DW_TAG_reference_type:
      return this->fromDIType(DDT->getBaseType()) + "*";
    default:
      return this->fromDIType(DDT->getBaseType());
    }
  }
  else if (auto DCT = llvm::dyn_cast<llvm::DICompositeType>(DT)) {
    switch (DCT->getTag()) {
    case llvm::dwarf::DW_TAG_array_type:
      return this->fromDIType(DCT->getBaseType());
    case llvm::dwarf::DW_TAG_structure_type:
      return "%struct." + DCT->getName().str();
    case llvm::dwarf::DW_TAG_enumeration_type:
      return "%enum." + DCT->getName().str();
    default:
      break;
    }
  }

  return "uk";
}

bool Checker::checkType(Instruction *I, Value *V, llvm::DIType *T) {
  auto PT = AZ->getValTy(I, V);
  auto DT = fromDIType(T);

  if (PT->isPtrTy()) {
    auto NT = PT->getNestTy();
    if (NT->isArrayTy() || NT->isStructTy()) {
      return NT->toString() == DT || NT->getNestTy()->toString() == DT;
    }
  }
  return PT->getNestTy()->toString() == DT;
}

}