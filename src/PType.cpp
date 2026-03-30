#include "PType.h"

namespace ptr {

// Start: PType

unique_ptr<PType> PType::fromLLVMTy(llvm::Type *ty) {
  if (ty->isPointerTy()) {
    return make_unique<PPtrTy>();
  } else if (ty->isArrayTy()) {
    auto aTy = llvm::cast<llvm::ArrayType>(ty);
    auto eTy = PType::fromLLVMTy(aTy->getElementType());
    return make_unique<PArrayTy>(aTy->getNumElements(), std::move(eTy));
  } else if (ty->isStructTy()) {
    auto sTy = llvm::cast<llvm::StructType>(ty);
    return make_unique<PStructTy>(sTy);
  } else if (ty->isVectorTy()) {
    auto vTy = llvm::cast<llvm::VectorType>(ty);
    auto eTy = PType::fromLLVMTy(vTy->getElementType());
    auto cnt = vTy->getElementCount().getFixedValue();
    return make_unique<PVectorTy>(!vTy->isScalableTy(), cnt, std::move(eTy));
  } else if (ty->isVoidTy()) {
    return make_unique<PVoidTy>();
  }
  return make_unique<PPlainTy>(ty);
}

// Start: PPlainType

PPlainTy::PPlainTy(llvm::Type *ty) {
  using llvm::Type;
  id = TypeID::Plain;
  switch (ty->getTypeID()) {
  case Type::IntegerTyID: {
    auto intTy = llvm::cast<llvm::IntegerType>(ty);
    plainTy = "i" + std::to_string(intTy->getBitWidth());
    break;
  }
  case Type::FloatTyID:
    plainTy = "float"; break;
  case Type::DoubleTyID:
    plainTy = "double"; break;
  case Type::HalfTyID:
    plainTy = "half"; break;
  case Type::BFloatTyID:
    plainTy = "bfloat"; break;
  case Type::X86_FP80TyID:
    plainTy = "x86_fp80"; break;
  case Type::FP128TyID:
    plainTy = "fp128"; break;
  case Type::PPC_FP128TyID:
    plainTy = "ppc_fp128"; break;
  case Type::LabelTyID:
    plainTy = "label"; break;
  case Type::TokenTyID:
    plainTy = "token"; break;
  case Type::MetadataTyID:
    plainTy = "metadata"; break;
  case Type::TargetExtTyID: {
    // Todo: 扩展对 TargetExt 类型的支持，处理相应内建函数的调用
    auto tarExTy = llvm::cast<llvm::TargetExtType>(ty);
    plainTy = "target(\"" + tarExTy->getName().str() + "\")";
    break;
  }
  case Type::X86_MMXTyID:
    plainTy = "x86_mmx"; break;
  case Type::X86_AMXTyID:
    plainTy = "x86_amx"; break;
  default:
    plainTy = "not_added"; break;
  }
}

// Start: PPtrTy

PPtrTy::PPtrTy(unique_ptr<PType> ty) {
  id = TypeID::Ptr;
  if (ty == nullptr) {
    pointeeTy = make_unique<PUkTy>();
  } else {
    pointeeTy = std::move(ty);
  }
}

unique_ptr<PType> PPtrTy::clone() const {
  return make_unique<PPtrTy>(pointeeTy->clone());
}

bool PPtrTy::compatWith(const PType& ty) const {
  if (ty.isPtrTy() || ty.isArrayTy() || ty.isStructTy()) {
    return pointeeTy->compatWith(*ty.getNestTy());
  }
  return false;
}

bool PPtrTy::updateNestTy(const PType *ty, size_t) {
  if (pointeeTy->equalTo(*ty)) {
    return false;
  }
  pointeeTy = ty->clone();
  return true;
}

// Start: PArrayTy

PArrayTy::PArrayTy(size_t cnt, unique_ptr<PType> ty) : elementCnt(cnt) {
  id = TypeID::Array;
  if (ty == nullptr) {
    elementTy = make_unique<PUkTy>();
  } else {
    elementTy = std::move(ty);
  }
}

string PArrayTy::toString() const {
  return "[" + std::to_string(elementCnt) + " x " + elementTy->toString() + "]"; 
}

unique_ptr<PType> PArrayTy::clone() const {
  return make_unique<PArrayTy>(elementCnt, elementTy->clone());
}

bool PArrayTy::compatWith(const PType& ty) const {
  if (ty.isArrayTy()) {
    return elementCnt == ty.getElementCnt() && elementTy->compatWith(*ty.getNestTy());
  }
  return false;
}

bool PArrayTy::updateNestTy(const PType *ty, size_t) {
  if (elementTy->equalTo(*ty)) {
    return false;
  }
  elementTy = ty->clone();
  return true;
}

// Start: PStructTy

PStructTy::PStructTy(llvm::StructType *st) {
  id = TypeID::Struct;
  name = st->hasName() ? st->getName() : "";
  if (st->isOpaque()) {
    opaque = true;
  } else {
    opaque = false;
    for (auto i = 0u; i < st->getNumElements(); i++) {
      elementTy.push_back(PType::fromLLVMTy(st->getElementType(i)));
    }
  }
}

string PStructTy::toString() const {
  if (name != "") {
    return "%" + name;
  } else {
    string str = "{";
    for (auto &eTy : elementTy) {
      if (str != "{") {
        str = str + ",";
      }
      str = str + " " + eTy->toString();
    }
    str = str + " }";
    return str;
  }
}

PType *PStructTy::getNestTy(size_t index) const { 
  return elementTy[index].get(); 
}

bool PStructTy::complete() const {
  if (name != "") {
    return true;
  }
  for (auto &eTy : elementTy) {
    if (!eTy->complete()) {
      return false;
    }
  }
  return true;
}

bool PStructTy::updateNestTy(const PType *ty, size_t index) {
  auto &eTy = elementTy[index];
  if (eTy->equalTo(*ty)) {
    return false;
  }
  eTy = ty->clone();
  return true;
}

unique_ptr<PType> PStructTy::clone() const {
  if (opaque) {
    return make_unique<PStructTy>(name);
  } else {
    auto newSt = make_unique<PStructTy>(name, false);
    for (auto &eTy : elementTy) {
      newSt->elementTy.push_back(eTy->clone());
    }
    return std::move(newSt);
  }
}

bool PStructTy::compatWith(const PType& ty) const {
  if (name != "") {
    return false;
  }
  if (ty.isStructTy()) {
    auto st = PType::cast<PStructTy>(&ty);
    if (!st->hasName()) {
      bool ret = true;
      for (auto i = 0u; i < elementTy.size(); i++) {
        ret &= elementTy[i]->compatWith(*ty.getNestTy(i));
      }
      return ret;
    }
  }
  return false;
}

// Start: PVectorTy

PVectorTy::PVectorTy(bool fixed, size_t cnt, unique_ptr<PType> ty) {
  id = TypeID::Vector;
  this->fixed = fixed;
  elementCnt = cnt;
  if (ty == nullptr) {
    elementTy = make_unique<PUkTy>();
  } else {
    elementTy = std::move(ty);
  }
}

string PVectorTy::toString() const {
  if (fixed) {
    return "<" + std::to_string(elementCnt) + " x " + elementTy->toString() + ">";
  }
  return "<vscale x " + std::to_string(elementCnt) + " x " + elementTy->toString() + ">";
}

unique_ptr<PType> PVectorTy::clone() const {
  return make_unique<PVectorTy>(fixed, elementCnt, elementTy->clone());
}

bool PVectorTy::compatWith(const PType& ty) const {
  if (ty.isVectorTy()) {
    return elementCnt == ty.getElementCnt() && elementTy->compatWith(*ty.getNestTy());
  }
  return false;
}

bool PVectorTy::updateNestTy(const PType *ty, size_t) {
  if (elementTy->equalTo(*ty)) {
    return false;
  }
  elementTy = ty->clone();
  return true;
}

// Start: PFnTy

PFnTy::PFnTy(llvm::Function *F) {
  id = TypeID::Fn;
  fn = F;
  name = F->getName();
  retTy = PType::fromLLVMTy(F->getReturnType());
  for (auto &arg : F->args()) {
    argTy.push_back(PType::fromLLVMTy(arg.getType()));
  }
  varArg = F->isVarArg();
}

PFnTy::PFnTy(const PFnTy& ty) {
  id = TypeID::Fn;
  fn = ty.fn;
  name = ty.name;
  retTy = ty.retTy->clone();
  for (auto &aTy : ty.argTy) {
    argTy.push_back(aTy->clone());
  }
  varArg = ty.varArg;
}

string PFnTy::toString() const {
  string str = "";
  for (auto i = 0u; i < argTy.size(); i++) {
    if (i > 0) {
      str = str + ", ";
    }
    str = str + argTy[i]->toString();
  }
  if (varArg) {
    str = str + ", ...";
  }
  return retTy->toString() + " (" + str + ")";
}

unique_ptr<PType> PFnTy::clone() const {
  return make_unique<PFnTy>(*this);
}

bool PFnTy::updateRetTy(const PType *T) {
  if (!T->complete() || retTy->equalTo(*T)) {
    return false;
  }
  if (retTy->compatWith(*T)) {
    retTy = T->clone();
    return true;
  }
  return false;
}

bool PFnTy::updateArgTy(const PType *T, size_t index) {
  if (argTy[index]->equalTo(*T)) {
    return false;
  }
  if (argTy[index]->compatWith(*T)) {
    argTy[index] = T->clone();
    return true;
  }
  return false;
}

}