#include "Printer.h"

namespace ptr {

void Printer::printValTy(Instruction *I, Value *V) const {
  OS << AZ->getValTy(I, V)->toString();
  OS << " ";
  V->printAsOperand(OS, false);
}

void Printer::printGlobalValTy(Value *V) const {
  OS << AZ->getGlobalTy(V)->toString();
  OS << " ";
  V->printAsOperand(OS, false);
}

void Printer::printFn(Function *F) const {
  if (F->isDeclaration()) {
    OS << "declare ";
  } else {
    OS << "define ";
  }

  auto FT = AZ->getFnTy(F);
  OS << FT->getRetTy()->toString() << " @" << F->getName() << "(";

  for (auto i = 0u; i < F->arg_size(); i++) {
    if (i > 0) {
      OS << ", ";
    }
    OS << FT->getArgTy(i)->toString() << " ";
    F->getArg(i)->printAsOperand(OS, false);
  }
  OS << ") ";

  if (F->isDeclaration()) {
    OS << "\n\n";
  } else {
    for (BasicBlock &B : *F) {
      printBlock(&B);
    }
    OS << "}\n\n";
  }
}

void Printer::printBlock(BasicBlock *B) const {
  B->printAsOperand(OS, false);
  if (B->isEntryBlock()) {
    OS << " {\n";
  } else {
    OS << ":\n";
  }
  for (Instruction &I : *B) {
    printInst(&I);
  }
}

void Printer::printInst(Instruction *I) const {
  if (I->isDebugOrPseudoInst()) {
    return;
  }
  
  OS << "  ";
  switch (I->getOpcode()) {
  case Instruction::Ret:
    printReturnInst(llvm::cast<llvm::ReturnInst>(I));
    break;
  case Instruction::Switch:
    printSwitchInst(llvm::cast<llvm::SwitchInst>(I));
    break;
  case Instruction::IndirectBr:
    printIndirectBrInst(llvm::cast<llvm::IndirectBrInst>(I));
    break;
  case Instruction::Add:
  case Instruction::FAdd:
  case Instruction::Sub:
  case Instruction::FSub:
  case Instruction::Mul:
  case Instruction::FMul:
  case Instruction::UDiv:
  case Instruction::SDiv:
  case Instruction::FDiv:
  case Instruction::URem:
  case Instruction::SRem:
  case Instruction::FRem:
  case Instruction::Shl:
  case Instruction::LShr:
  case Instruction::AShr:
  case Instruction::And:
  case Instruction::Or:
  case Instruction::Xor:
    printBinaryOpInst(I);
    break;
  case Instruction::ExtractValue:
    printExtractValueInst(llvm::cast<llvm::ExtractValueInst>(I));
    break;
  case Instruction::InsertValue:
    printInsertValueInst(llvm::cast<llvm::InsertValueInst>(I));
    break;
  case Instruction::Alloca:
    printAllocaInst(llvm::cast<llvm::AllocaInst>(I));
    break;
  case Instruction::Load:
    printLoadInst(llvm::cast<llvm::LoadInst>(I));
    break;
  case Instruction::AtomicRMW:
    printAtomicRMWInst(llvm::cast<llvm::AtomicRMWInst>(I));
    break;
  case Instruction::GetElementPtr:
    printGetElementPtrInst(llvm::cast<llvm::GetElementPtrInst>(I));
    break;
  case Instruction::Trunc:
  case Instruction::ZExt:
  case Instruction::SExt:
  case Instruction::FPTrunc:
  case Instruction::FPExt:
  case Instruction::FPToUI:
  case Instruction::FPToSI:
  case Instruction::UIToFP:
  case Instruction::SIToFP:
  case Instruction::IntToPtr:
  case Instruction::PtrToInt:
  case Instruction::BitCast:
  case Instruction::AddrSpaceCast:
    printTurnToInst(I);
    break;
  case Instruction::ICmp:
  case Instruction::FCmp:
    printCmpInst(I);
    break;
  case Instruction::PHI:
    printPHINode(llvm::cast<llvm::PHINode>(I));
    break;
  case Instruction::Call:
    printCallBase(llvm::cast<llvm::CallInst>(I));
    break;
  case Instruction::Invoke:
    printInvokeInst(llvm::cast<llvm::InvokeInst>(I));
    break;
  case Instruction::CallBr:
    printCallBrInst(llvm::cast<llvm::CallBrInst>(I));
    break;
  default:
    printCommonInst(I);
  }
  OS << "\n";
}

void Printer::printCommonInst(Instruction *I) const {
  if (!I->getType()->isVoidTy()) {
    I->printAsOperand(OS, false);
    OS << " = ";
  }
  OS << I->getOpcodeName();
  for (auto i = 0u; i < I->getNumOperands(); i++) {
    if (i > 0) {
      OS << ",";
    }
    OS << " ";
    printValTy(I, I->getOperand(i));
  }
}

void Printer::printCallBase(llvm::CallBase *I) const {
  if (!I->getType()->isVoidTy()) {
    I->printAsOperand(OS, false);
    OS << " = ";
  }
  OS << I->getOpcodeName() << " ";

  if (I->isIndirectCall() || I->isInlineAsm()) {
    printValTy(I, I->getCalledOperand());
  } else {
    auto F = I->getCalledFunction();
    OS << AZ->getFnTy(F)->toString() << " " << F->getName();
  }

  OS << "(";
  for (auto i = 0u; i < I->arg_size(); i++) {
    auto arg = I->getArgOperand(i);
    if (i > 0) {
      OS << ", ";
    }
    printValTy(I, arg);
  }
  OS << ")";
}

void Printer::printReturnInst(llvm::ReturnInst *I) const {
  OS << "ret ";
  auto val = I->getReturnValue();
  if (val == nullptr) {
    OS << "void";
  } else {
    printValTy(I, val);
  }
}

void Printer::printSwitchInst(llvm::SwitchInst *I) const {
  OS << "switch ";
  printValTy(I, I->getCondition());
  OS << " ";
  printValTy(I, I->getDefaultDest());
  OS << " [ ";
  for (auto &C : I->cases()) {
    printValTy(I, C.getCaseValue());
    OS << " ";
    printValTy(I, C.getCaseSuccessor());
    OS << " ";
  }
  OS << "]";
}

void Printer::printIndirectBrInst(llvm::IndirectBrInst *I) const {
  OS << "indirectbr ";
  printValTy(I, I->getAddress());
  OS << ", [";
  for (auto i = 0u; i < I->getNumSuccessors(); i++) {
    if (i != 0) {
      OS << ",";
    }
    printValTy(I, I->getSuccessor(i));
  }
}

void Printer::printBinaryOpInst(Instruction *I) const {
  I->printAsOperand(OS, false);
  OS << " = " << I->getOpcodeName() << " ";
  printValTy(I, I->getOperand(0));
  OS << ", ";
  I->getOperand(1)->printAsOperand(OS, false);
}

void Printer::printExtractValueInst(llvm::ExtractValueInst *I) const {
  I->printAsOperand(OS, false);
  OS << " = " << I->getOpcodeName() << " ";
  printValTy(I, I->getAggregateOperand());
  for (auto i : I->indices()) {
    OS << ", " << i;
  }
}

void Printer::printInsertValueInst(llvm::InsertValueInst *I) const {
  I->printAsOperand(OS, false);
  OS << " = " << I->getOpcodeName() << " ";
  printValTy(I, I->getAggregateOperand());
  printValTy(I, I->getInsertedValueOperand());
  for (auto i : I->indices()) {
    OS << ", " << i;
  }
}

void Printer::printAllocaInst(llvm::AllocaInst *I) const {
  I->printAsOperand(OS, false);
  OS << " = " << I->getOpcodeName() << " ";
  auto VT = AZ->getValTy(I, I);
  auto AT = VT->getNestTy();
  OS << AT->toString();
  if (I->isArrayAllocation()) {
    OS << ", ";
    if (auto size = llvm::dyn_cast<llvm::ConstantInt>(I->getArraySize())) {
      OS << size->getZExtValue();
    } else {
      I->getArraySize()->printAsOperand(errs(), false);
    }
  }
}

void Printer::printLoadInst(llvm::LoadInst *I) const {
  I->printAsOperand(OS, false);
  OS << " = " << I->getOpcodeName() << " ";
  OS << AZ->getValTy(I, I)->toString() << ", ";
  printValTy(I, I->getPointerOperand());
}

void Printer::printAtomicRMWInst(llvm::AtomicRMWInst *I) const {
  I->printAsOperand(OS, false);
  OS << " = " << I->getOpcodeName() << " ";
  OS << llvm::AtomicRMWInst::getOperationName(I->getOperation());
  for (auto i = 0u; i < I->getNumOperands(); i++) {
    if (i > 0) {
      OS << ",";
    }
    OS << " ";
    printValTy(I, I->getOperand(i));
  }
}

void Printer::printGetElementPtrInst(llvm::GetElementPtrInst *I) const {
  I->printAsOperand(OS, false);
  OS << " = " << I->getOpcodeName() << " ";
  auto T = AZ->getValTy(I, I->getPointerOperand());
  if (T->isVectorTy()) {
    auto ptrTy = PType::cast<PVectorTy>(T)->getNestTy();
    OS << ptrTy->getNestTy()->toString();
  } else if (T->isPtrTy() && T->getNestTy()->isUkTy()) {
    OS << T->toString();
  } else {
    OS << T->getNestTy()->toString();
  }
  for (auto i = 0u; i < I->getNumOperands(); i++) {
    OS << ", ";
    printValTy(I, I->getOperand(i));
  }
}

void Printer::printTurnToInst(Instruction *I) const {
  I->printAsOperand(OS, false);
  OS << " = " << I->getOpcodeName() << " ";
  printValTy(I, I->getOperand(0));
  OS << " to " << AZ->getValTy(I, I)->toString();
}

void Printer::printCmpInst(Instruction *I) const {
  I->printAsOperand(OS, false);
  OS << " = " << I->getOpcodeName() << " ";
  auto CI = llvm::cast<llvm::CmpInst>(I);
  OS << CI->getPredicate() << " ";
  printValTy(I, I->getOperand(0));
  OS << ", ";
  I->getOperand(1)->printAsOperand(OS, false);
}

void Printer::printPHINode(llvm::PHINode *I) const {
  I->printAsOperand(OS, false);
  OS << " = " << I->getOpcodeName() << " ";
  OS << AZ->getValTy(I, I)->toString();
  for (auto i = 0u; i < I->getNumIncomingValues(); i++) {
    if (i > 0) {
      OS << ",";
    }
    OS << " [ ";
    I->getIncomingValue(i)->printAsOperand(OS, false);
    OS << ", ";
    I->getIncomingBlock(i)->printAsOperand(OS, false);
    OS << " ]";
  }
}

void Printer::printInvokeInst(llvm::InvokeInst *I) const {
  printCallBase(I);
  OS << " to ";
  printValTy(I, I->getOperand(1));
  OS << " unwind ";
  printValTy(I, I->getOperand(2));
}

void Printer::printCallBrInst(llvm::CallBrInst *I) const {
  printCallBase(I);
  OS << " to ";
  printValTy(I, I->getOperand(1));
  OS << " [";
  for (auto i = 0u; i < I->getNumIndirectDests(); i++) {
    OS << (i > 0 ? ", " : "");
    printValTy(I, I->getIndirectDest(i));
  }
  OS << "]";
}

void Printer::printModule(Module *M) const {
  for (auto st : M->getIdentifiedStructTypes()) {
    st->print(OS, false, true);
    OS << " = type ";
    if (st->isOpaque()) {
      OS << "opaque\n";
    } else {
      OS << "{ ";
      auto pst = AZ->getGlobalStructTy(st->getName().str());
      int cnt = pst->getElementCnt();
      if (cnt != 0) {
        OS << pst->getNestTy()->toString();
        for (int i = 1; i < cnt; i++) {
          OS << ", " << pst->getNestTy(i)->toString();
        }
        OS << " ";
      }
      OS << "}\n";
    }
  }
  
  if (M->getIdentifiedStructTypes().size()) {
    OS << "\n";
  }

  for (auto &gl : M->globals()) {
    gl.printAsOperand(OS, false);
    if (gl.hasInitializer()) {
      OS << " = ";
      printGlobalValTy(gl.getInitializer());
    } else if (gl.isDeclaration()) {
      OS << " = external global " << AZ->getGlobalTy(&gl)->getNestTy()->toString();
    } else {
      OS << " = global " << AZ->getGlobalTy(&gl)->getNestTy()->toString();
    }
    OS << "\n";
  }

  if (M->global_size()) {
    OS << "\n";
  }

  for (Function &F : *M) {
    printFn(&F);
  }
}

}