#include "Checker.h"

using llvm::errs;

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

        // Use the alloca instruction's own instInfoMap, not the dbg.declare's
        auto *AI = llvm::dyn_cast<llvm::AllocaInst>(V->stripPointerCasts());
        const PType *VT;
        if (AI != nullptr) {
          VT = AZ->getValTy(AI, AI);
        } else {
          VT = AZ->getValTy(I, V);
        }

        // errs() << "For value ";
        // V->printAsOperand(errs(), false);
        // errs() << " -> check: " << VT->toString() << ", " << fromDIType(DV->getType()) << "\n";

        if (checkType(VT, DV->getType())) {
          ST->correct++;
          errs() << "  correct.\n";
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
    case llvm::dwarf::DW_TAG_typedef: {
      auto DDBT = DDT->getBaseType();
      if (!DDBT) {
        return "i8";
      }
      if (auto DCT = llvm::dyn_cast<llvm::DICompositeType>(DDBT)) {
        switch (DCT->getTag()) {
        case llvm::dwarf::DW_TAG_array_type:
          return this->fromDIType(DDT->getBaseType());
        case llvm::dwarf::DW_TAG_structure_type:
          return "%struct." + DDT->getName().str();
        case llvm::dwarf::DW_TAG_enumeration_type:
          return "%enum." + DDT->getName().str();
        default:
          break;
        }
      } else {
        return this->fromDIType(DDT->getBaseType());
      }
    }
      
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

  return "i8";
}

bool Checker::checkType(const PType *PT, llvm::DIType *T) {
  auto DT = fromDIType(T);
  
  // Check if DT matches a pointer to some type by recursively stripping
  // aggregate layers (array/struct/vector). This handles pointer decay:
  // e.g., [3 x [4 x i32]]* should match i32* (3-level recursion)
  auto matchesDecayedPtr = [&](const PType *base) -> bool {
    const PType *cur = base;
    while (cur) {
      if (cur->toString() + "*" == DT) return true;
      if (cur->isArrayTy() || cur->isVectorTy() ||
          (cur->isStructTy() && cur->complete())) {
        cur = cur->getNestTy();
      } else {
        break;
      }
    }
    return false;
  };

  bool ret = false;
  if (PT->isPtrTy()) {
    auto NT = PT->getNestTy();

    // Opaque structs have no elements — cannot call getNestTy() on them
    if (NT->isStructTy() && NT->isOpaque()) {
      ret = NT->toString() == DT;
    } else if (NT->isArrayTy() || NT->isStructTy() || NT->isVectorTy()) {
      // Direct aggregate match (without pointer): e.g., [3 x i32] == [3 x i32]
      // Or pointer to first element: e.g., %struct.S* vs i32* (struct addr == first elem addr)
      ret = NT->toString() == DT ||
            NT->getNestTy()->toString() == DT ||
            NT->getNestTy()->toString() + "*" == DT;
      // Pointer decay match: recursively strip aggregate, check "element*" == DT
      if (!ret) ret = matchesDecayedPtr(NT);
    } else if (NT->isPtrTy()) {
      auto NNT = NT->getNestTy();
      // Opaque struct: cannot call getNestTy() — only compare its own toString+*
      if (NNT->isStructTy() && NNT->isOpaque()) {
        ret = NNT->toString() + "*" == DT;
      } else if (NNT->isArrayTy() || NNT->isStructTy() || NNT->isVectorTy()) {
        ret = NNT->toString() + "*" == DT || NNT->getNestTy()->toString() + "*" == DT;
        if (!ret) ret = matchesDecayedPtr(NNT);
      } else {
        ret = NT->toString() == DT;
      }
    } else {
      ret = NT->toString() == DT;
    }
  } else if (PT->hasNestTy()) {
    ret = PT->getNestTy()->toString() == DT;
  } else {
    return false;
  }

  return ret;
}

}