#include "Printer.h"

namespace ptr {

void Printer::printValTy(Instruction *I, Value *V) {
  stream << AZ->getValTy(I, V)->toString();
  stream << " ";
  V->printAsOperand(stream, false);
}

void Printer::printGlobalValTy(Value *V) {
  stream << AZ->getGlobalTy(V)->toString();
  stream << " ";
  V->printAsOperand(stream, false);
}

void Printer::printFn(Function *F) {
  if (F->isDeclaration()) {
    stream << "declare ";
  } else {
    stream << "define ";
  }

  auto FT = AZ->getFnTy(F);
  stream << FT->getRetTy()->toString() << " @" << F->getName() << "(";

  for (auto i = 0u; i < F->arg_size(); i++) {
    if (i > 0) {
      stream << ", ";
    }
    stream << FT->getArgTy(i)->toString() << " ";
    F->getArg(i)->printAsOperand(stream, false);
  }
  stream << ") ";

  if (F->isDeclaration()) {
    stream << "\n\n";
  } else {
    for (BasicBlock &B : *F) {
      printBlock(&B);
    }
    stream << "}\n\n";
  }
}

void Printer::printBlock(BasicBlock *B) {
  B->printAsOperand(stream, false);
  if (B->isEntryBlock()) {
    stream << " {\n";
  } else {
    stream << ":\n";
  }
  for (Instruction &I : *B) {
    printInst(&I);
  }
}

void Printer::printInst(Instruction *I) {
  if (I->isDebugOrPseudoInst()) {
    return;
  }
  
  stream << "  ";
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
  stream << "\n";
}

void Printer::printCommonInst(Instruction *I) {
  if (!I->getType()->isVoidTy()) {
    I->printAsOperand(stream, false);
    stream << " = ";
  }
  stream << I->getOpcodeName();
  for (auto i = 0u; i < I->getNumOperands(); i++) {
    if (i > 0) {
      stream << ",";
    }
    stream << " ";
    printValTy(I, I->getOperand(i));
  }
}

void Printer::printCallBase(llvm::CallBase *I) {
  if (!I->getType()->isVoidTy()) {
    I->printAsOperand(stream, false);
    stream << " = ";
  }
  stream << I->getOpcodeName() << " ";

  if (I->isIndirectCall() || I->isInlineAsm()) {
    printValTy(I, I->getCalledOperand());
  } else {
    auto F = I->getCalledFunction();
    stream << AZ->getFnTy(F)->toString() << " " << F->getName();
  }

  stream << "(";
  for (auto i = 0u; i < I->arg_size(); i++) {
    auto arg = I->getArgOperand(i);
    if (i > 0) {
      stream << ", ";
    }
    printValTy(I, arg);
  }
  stream << ")";
}

void Printer::printReturnInst(llvm::ReturnInst *I) {
  stream << "ret ";
  auto val = I->getReturnValue();
  if (val == nullptr) {
    stream << "void";
  } else {
    printValTy(I, val);
  }
}

void Printer::printSwitchInst(llvm::SwitchInst *I) {
  stream << "switch ";
  printValTy(I, I->getCondition());
  stream << " ";
  printValTy(I, I->getDefaultDest());
  stream << " [ ";
  for (auto &C : I->cases()) {
    printValTy(I, C.getCaseValue());
    stream << " ";
    printValTy(I, C.getCaseSuccessor());
    stream << " ";
  }
  stream << "]";
}

void Printer::printIndirectBrInst(llvm::IndirectBrInst *I) {
  stream << "indirectbr ";
  printValTy(I, I->getAddress());
  stream << ", [";
  for (auto i = 0u; i < I->getNumSuccessors(); i++) {
    if (i != 0) {
      stream << ",";
    }
    printValTy(I, I->getSuccessor(i));
  }
}

void Printer::printBinaryOpInst(Instruction *I) {
  I->printAsOperand(stream, false);
  stream << " = " << I->getOpcodeName() << " ";
  printValTy(I, I->getOperand(0));
  stream << ", ";
  I->getOperand(1)->printAsOperand(stream, false);
}

void Printer::printExtractValueInst(llvm::ExtractValueInst *I) {
  I->printAsOperand(stream, false);
  stream << " = " << I->getOpcodeName() << " ";
  printValTy(I, I->getAggregateOperand());
  for (auto i : I->indices()) {
    stream << ", " << i;
  }
}

void Printer::printInsertValueInst(llvm::InsertValueInst *I) {
  I->printAsOperand(stream, false);
  stream << " = " << I->getOpcodeName() << " ";
  printValTy(I, I->getAggregateOperand());
  printValTy(I, I->getInsertedValueOperand());
  for (auto i : I->indices()) {
    stream << ", " << i;
  }
}

void Printer::printAllocaInst(llvm::AllocaInst *I) {
  I->printAsOperand(stream, false);
  stream << " = " << I->getOpcodeName() << " ";
  auto VT = AZ->getValTy(I, I);
  auto AT = VT->getNestTy();
  stream << AT->toString();
  if (I->isArrayAllocation()) {
    stream << ", ";
    if (auto size = llvm::dyn_cast<llvm::ConstantInt>(I->getArraySize())) {
      stream << size->getZExtValue();
    } else {
      I->getArraySize()->printAsOperand(stream, false);
    }
  }
}

void Printer::printLoadInst(llvm::LoadInst *I) {
  I->printAsOperand(stream, false);
  stream << " = " << I->getOpcodeName() << " ";
  stream << AZ->getValTy(I, I)->toString() << ", ";
  printValTy(I, I->getPointerOperand());
}

void Printer::printAtomicRMWInst(llvm::AtomicRMWInst *I) {
  I->printAsOperand(stream, false);
  stream << " = " << I->getOpcodeName() << " ";
  stream << llvm::AtomicRMWInst::getOperationName(I->getOperation());
  for (auto i = 0u; i < I->getNumOperands(); i++) {
    if (i > 0) {
      stream << ",";
    }
    stream << " ";
    printValTy(I, I->getOperand(i));
  }
}

void Printer::printGetElementPtrInst(llvm::GetElementPtrInst *I) {
  I->printAsOperand(stream, false);
  stream << " = " << I->getOpcodeName() << " ";
  auto T = AZ->getValTy(I, I->getPointerOperand());
  if (T->isVectorTy()) {
    auto ptrTy = PType::cast<PVectorTy>(T)->getNestTy();
    stream << ptrTy->getNestTy()->toString();
  } else if (T->isPtrTy() && T->getNestTy()->isUkTy()) {
    stream << T->toString();
  } else {
    stream << T->getNestTy()->toString();
  }
  for (auto i = 0u; i < I->getNumOperands(); i++) {
    stream << ", ";
    printValTy(I, I->getOperand(i));
  }
}

void Printer::printTurnToInst(Instruction *I) {
  I->printAsOperand(stream, false);
  stream << " = " << I->getOpcodeName() << " ";
  printValTy(I, I->getOperand(0));
  stream << " to " << AZ->getValTy(I, I)->toString();
}

void Printer::printCmpInst(Instruction *I) {
  I->printAsOperand(stream, false);
  stream << " = " << I->getOpcodeName() << " ";
  auto CI = llvm::cast<llvm::CmpInst>(I);
  stream << CI->getPredicate() << " ";
  printValTy(I, I->getOperand(0));
  stream << ", ";
  I->getOperand(1)->printAsOperand(stream, false);
}

void Printer::printPHINode(llvm::PHINode *I) {
  I->printAsOperand(stream, false);
  stream << " = " << I->getOpcodeName() << " ";
  stream << AZ->getValTy(I, I)->toString();
  for (auto i = 0u; i < I->getNumIncomingValues(); i++) {
    if (i > 0) {
      stream << ",";
    }
    stream << " [ ";
    I->getIncomingValue(i)->printAsOperand(stream, false);
    stream << ", ";
    I->getIncomingBlock(i)->printAsOperand(stream, false);
    stream << " ]";
  }
}

void Printer::printInvokeInst(llvm::InvokeInst *I) {
  printCallBase(I);
  stream << " to ";
  printValTy(I, I->getOperand(1));
  stream << " unwind ";
  printValTy(I, I->getOperand(2));
}

void Printer::printCallBrInst(llvm::CallBrInst *I) {
  printCallBase(I);
  stream << " to ";
  printValTy(I, I->getOperand(1));
  stream << " [";
  for (auto i = 0u; i < I->getNumIndirectDests(); i++) {
    stream << (i > 0 ? ", " : "");
    printValTy(I, I->getIndirectDest(i));
  }
  stream << "]";
}

void Printer::printModule(Module *M) {
  for (auto st : M->getIdentifiedStructTypes()) {
    st->print(stream, false, true);
    stream << " = type ";
    if (st->isOpaque()) {
      stream << "opaque\n";
    } else {
      stream << "{ ";
      auto pst = AZ->getGlobalStructTy(st->getName().str());
      int cnt = pst->getElementCnt();
      if (cnt != 0) {
        stream << pst->getNestTy()->toString();
        for (int i = 1; i < cnt; i++) {
          stream << ", " << pst->getNestTy(i)->toString();
        }
        stream << " ";
      }
      stream << "}\n";
    }
  }
  
  if (M->getIdentifiedStructTypes().size()) {
    stream << "\n";
  }

  for (auto &gl : M->globals()) {
    gl.printAsOperand(stream, false);
    if (gl.hasInitializer()) {
      stream << " = ";
      printGlobalValTy(gl.getInitializer());
    } else if (gl.isDeclaration()) {
      stream << " = external global " << AZ->getGlobalTy(&gl)->getNestTy()->toString();
    } else {
      stream << " = global " << AZ->getGlobalTy(&gl)->getNestTy()->toString();
    }
    stream << "\n";
  }

  if (M->global_size()) {
    stream << "\n";
  }

  for (Function &F : *M) {
    printFn(&F);
  }

  // Flush batch buffer to actual output stream
  stream.flush();
  OS << buf;
  OS.flush();
}

}