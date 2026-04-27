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
        auto VT = AZ->getValTy(I, V);

        errs() << "For value ";
        V->printAsOperand(errs(), false);

        if (VT->complete()) {
          ST->detect++;
        }

        if (checkType(VT, DV->getType())) {
          ST->correct++;
        }
      }
    }
  }
}

string Checker::fromDIType(llvm::DIType *DT) {
  if (!DT) {
    return "uk";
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

bool Checker::checkType(const PType *PT, llvm::DIType *T) {
  auto DT = fromDIType(T);
  bool ret = false;

  errs() << " -> check: " << PT->toString() << ", " << DT << "\n";
  if (PT->isPtrTy()) {
    auto NT = PT->getNestTy();
    if (NT->isArrayTy() || NT->isStructTy() || NT->isVectorTy()) {
      ret = NT->toString() == DT || NT->getNestTy()->toString() == DT;
    } else if (NT->isPtrTy()) {
      auto NNT = NT->getNestTy();
      if (NNT->isArrayTy() || NNT->isStructTy() || NNT->isVectorTy()) {
        ret = NNT->toString() + "*" == DT || NNT->getNestTy()->toString() + "*" == DT;
      } else {
        ret = PT->getNestTy()->toString() == DT;
      }
    } else {
      ret = PT->getNestTy()->toString() == DT;
    }
  } else if (PT->hasNestTy()) {
    ret = PT->getNestTy()->toString() == DT;
  } else {
    return false;
  }

  errs() << "  " << (ret ? "Correct" : "Error") << "\n";
  return ret;
}

}