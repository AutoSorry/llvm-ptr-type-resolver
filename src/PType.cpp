#include "PType.h"

namespace ptr {

// ============================================================
// PType base — default implementations
// ============================================================

string PType::computeToString() const {
  return "";
}

size_t PType::getHash() const {
  return 0;
}

bool PType::structureEquals(const PType &) const {
  return false;
}

// ============================================================
// PUkTy
// ============================================================

size_t PUkTy::getHash() const {
  if (cachedHash == 0) {
    cachedHash = static_cast<size_t>(TypeID::Uk);
  }
  return cachedHash;
}

bool PUkTy::structureEquals(const PType &other) const {
  return other.isUkTy();
}

// ============================================================
// PVoidTy
// ============================================================

size_t PVoidTy::getHash() const {
  if (cachedHash == 0) {
    cachedHash = static_cast<size_t>(TypeID::Void);
  }
  return cachedHash;
}

bool PVoidTy::structureEquals(const PType &other) const {
  return other.isVoidTy();
}

bool PVoidTy::compatWith(const PType &ty) const {
  // void is compatible with void only
  return ty.isVoidTy();
}

// ============================================================
// PPlainTy
// ============================================================

PPlainTy::PPlainTy(llvm::Type *ty) {
  using llvm::Type;
  id = TypeID::Plain;
  switch (ty->getTypeID()) {
  case Type::IntegerTyID: {
    auto intTy = llvm::cast<llvm::IntegerType>(ty);
    plainTy = "i" + std::to_string(intTy->getBitWidth());
    break;
  }
  case Type::FloatTyID:    plainTy = "float"; break;
  case Type::DoubleTyID:   plainTy = "double"; break;
  case Type::HalfTyID:     plainTy = "half"; break;
  case Type::BFloatTyID:   plainTy = "bfloat"; break;
  case Type::X86_FP80TyID: plainTy = "x86_fp80"; break;
  case Type::FP128TyID:    plainTy = "fp128"; break;
  case Type::PPC_FP128TyID: plainTy = "ppc_fp128"; break;
  case Type::LabelTyID:    plainTy = "label"; break;
  case Type::TokenTyID:    plainTy = "token"; break;
  case Type::MetadataTyID: plainTy = "metadata"; break;
  case Type::TargetExtTyID: {
    auto tarExTy = llvm::cast<llvm::TargetExtType>(ty);
    plainTy = "target(\"" + tarExTy->getName().str() + "\")";
    break;
  }
  case Type::X86_MMXTyID:  plainTy = "x86_mmx"; break;
  case Type::X86_AMXTyID:  plainTy = "x86_amx"; break;
  default:                 plainTy = "not_added"; break;
  }
}

size_t PPlainTy::getHash() const {
  if (cachedHash == 0) {
    auto h = static_cast<size_t>(TypeID::Plain);
    cachedHash = hashCombine(h, std::hash<string>{}(plainTy));
  }
  return cachedHash;
}

bool PPlainTy::structureEquals(const PType &other) const {
  if (!other.isPlainTy()) return false;
  return plainTy == static_cast<const PPlainTy*>(&other)->plainTy;
}

bool PPlainTy::compatWith(const PType &ty) const {
  if (!ty.isPlainTy()) return false;
  return plainTy == static_cast<const PPlainTy*>(&ty)->plainTy;
}

// ============================================================
// PPtrTy
// ============================================================

PPtrTy::PPtrTy(const PType *pointee)
  : pointeeTy(pointee) {
  id = TypeID::Ptr;
}

string PPtrTy::computeToString() const {
  return pointeeTy->toString() + "*";
}

size_t PPtrTy::getHash() const {
  if (cachedHash == 0) {
    cachedHash = hashCombine(static_cast<size_t>(TypeID::Ptr),
                             pointeeTy->getHash());
  }
  return cachedHash;
}

bool PPtrTy::structureEquals(const PType &other) const {
  if (!other.isPtrTy()) return false;
  return pointeeTy->structureEquals(
           *static_cast<const PPtrTy*>(&other)->pointeeTy);
}

bool PPtrTy::compatWith(const PType &ty) const {
  if (ty.isPtrTy() || ty.isArrayTy()) {
    return pointeeTy->compatWith(*ty.getNestTy());
  }
  return false;
}

// ============================================================
// PArrayTy
// ============================================================

PArrayTy::PArrayTy(size_t cnt, const PType *element)
  : elementTy(element), elementCnt(cnt) {
  id = TypeID::Array;
}

string PArrayTy::computeToString() const {
  return "[" + std::to_string(elementCnt) + " x " +
         elementTy->toString() + "]";
}

size_t PArrayTy::getHash() const {
  if (cachedHash == 0) {
    cachedHash = hashCombine(
                   hashCombine(static_cast<size_t>(TypeID::Array), elementCnt),
                   elementTy->getHash());
  }
  return cachedHash;
}

bool PArrayTy::structureEquals(const PType &other) const {
  if (!other.isArrayTy()) return false;
  auto *arr = static_cast<const PArrayTy*>(&other);
  return elementCnt == arr->elementCnt &&
         elementTy->structureEquals(*arr->elementTy);
}

bool PArrayTy::compatWith(const PType &ty) const {
  if (ty.isArrayTy()) {
    return elementCnt == ty.getElementCnt() &&
           elementTy->compatWith(*ty.getNestTy());
  }
  return false;
}

// ============================================================
// PVectorTy
// ============================================================

PVectorTy::PVectorTy(bool fixed_, size_t cnt, const PType *element)
  : elementTy(element), elementCnt(cnt), fixed(fixed_) {
  id = TypeID::Vector;
}

string PVectorTy::computeToString() const {
  if (fixed) {
    return "<" + std::to_string(elementCnt) + " x " +
           elementTy->toString() + ">";
  } else {
    return "<vscale x " + std::to_string(elementCnt) + " x " +
           elementTy->toString() + ">";
  }
}

size_t PVectorTy::getHash() const {
  if (cachedHash == 0) {
    cachedHash = hashCombine(
                   hashCombine(
                     hashCombine(static_cast<size_t>(TypeID::Vector),
                                 static_cast<size_t>(fixed ? 1 : 0)),
                     elementCnt),
                   elementTy->getHash());
  }
  return cachedHash;
}

bool PVectorTy::structureEquals(const PType &other) const {
  if (!other.isVectorTy()) return false;
  auto *vec = static_cast<const PVectorTy*>(&other);
  return fixed == vec->fixed &&
         elementCnt == vec->elementCnt &&
         elementTy->structureEquals(*vec->elementTy);
}

bool PVectorTy::compatWith(const PType &ty) const {
  if (ty.isVectorTy()) {
    return elementCnt == ty.getElementCnt() &&
           elementTy->compatWith(*ty.getNestTy());
  }
  return false;
}

// ============================================================
// PStructTy
// ============================================================

PStructTy::PStructTy(string _name, bool _opaque)
  : name(_name), opaque(_opaque) {
  id = TypeID::Struct;
}

PStructTy::PStructTy(string _name, bool _opaque,
                     SmallVector<const PType *> elems)
  : name(_name), opaque(_opaque), elementTy(std::move(elems)) {
  id = TypeID::Struct;
}

PStructTy::PStructTy(llvm::StructType *st) {
  id = TypeID::Struct;
  name = st->hasName() ? st->getName().str() : "";
  if (st->isOpaque()) {
    opaque = true;
  } else {
    opaque = false;
    for (auto i = 0u; i < st->getNumElements(); i++) {
      elementTy.push_back(PType::fromLLVMTy(st->getElementType(i)));
    }
  }
}

const PType *PStructTy::getNestTy(size_t index) const {
  return elementTy[index];
}

bool PStructTy::complete() const {
  if (name != "") return true;
  for (auto &eTy : elementTy) {
    if (!eTy->complete()) return false;
  }
  return true;
}

string PStructTy::computeToString() const {
  if (name != "") {
    return "%" + name;
  } else {
    string str = "{";
    for (auto &eTy : elementTy) {
      if (str != "{") str = str + ",";
      str = str + " " + eTy->toString();
    }
    str = str + " }";
    return str;
  }
}

size_t PStructTy::getHash() const {
  if (cachedHash == 0) {
    size_t h = static_cast<size_t>(TypeID::Struct);
    h = hashCombine(h, std::hash<string>{}(name));
    h = hashCombine(h, static_cast<size_t>(opaque ? 1 : 0));
    for (auto &eTy : elementTy) {
      h = hashCombine(h, eTy->getHash());
    }
    cachedHash = h;
  }
  return cachedHash;
}

bool PStructTy::structureEquals(const PType &other) const {
  if (!other.isStructTy()) return false;
  auto *st = static_cast<const PStructTy*>(&other);
  if (name != st->name || opaque != st->opaque ||
      elementTy.size() != st->elementTy.size()) return false;
  for (auto i = 0u; i < elementTy.size(); i++) {
    if (!elementTy[i]->structureEquals(*st->elementTy[i])) return false;
  }
  return true;
}

bool PStructTy::compatWith(const PType &ty) const {
  if (ty.isStructTy()) {
    auto *st = static_cast<const PStructTy*>(&ty);
    if (name != "") {
      return name == st->name;
    }
    if (st->name == "") {
      bool ret = true;
      for (auto i = 0u; i < elementTy.size(); i++) {
        ret &= elementTy[i]->compatWith(*ty.getNestTy(i));
      }
      return ret;
    }
  }
  return false;
}

// ============================================================
// PFnTy
// ============================================================

PFnTy::PFnTy(llvm::Function *F, const PType *ret,
             SmallVector<const PType *> args, bool var)
  : fn(F), retTy(ret), argTy(std::move(args)), varArg(var) {
  id = TypeID::Fn;
  name = F->getName().str();
}

string PFnTy::computeToString() const {
  string str = "";
  for (auto i = 0u; i < argTy.size(); i++) {
    if (i > 0) str = str + ", ";
    str = str + argTy[i]->toString();
  }
  if (varArg) str = str + ", ...";
  return retTy->toString() + " (" + str + ")";
}

size_t PFnTy::getHash() const {
  if (cachedHash == 0) {
    size_t h = static_cast<size_t>(TypeID::Fn);
    h = hashCombine(h, std::hash<string>{}(name));
    h = hashCombine(h, retTy->getHash());
    h = hashCombine(h, varArg ? 1 : 0);
    for (auto &aTy : argTy) {
      h = hashCombine(h, aTy->getHash());
    }
    cachedHash = h;
  }
  return cachedHash;
}

bool PFnTy::structureEquals(const PType &other) const {
  if (!other.isFnTy()) return false;
  auto *ft = static_cast<const PFnTy*>(&other);
  if (name != ft->name || varArg != ft->varArg ||
      argTy.size() != ft->argTy.size()) return false;
  if (!retTy->structureEquals(*ft->retTy)) return false;
  for (auto i = 0u; i < argTy.size(); i++) {
    if (!argTy[i]->structureEquals(*ft->argTy[i])) return false;
  }
  return true;
}

// ============================================================
// Static PType::fromLLVMTy — fallback, returns raw non-pooled ptrs
// Preferred: use TypePool::fromLLVMTy
// ============================================================

const PType *PType::fromLLVMTy(llvm::Type *ty) {
  if (ty->isPointerTy()) {
    return new PPtrTy(nullptr);
  } else if (ty->isArrayTy()) {
    auto aTy = llvm::cast<llvm::ArrayType>(ty);
    auto eTy = PType::fromLLVMTy(aTy->getElementType());
    return new PArrayTy(aTy->getNumElements(), eTy);
  } else if (ty->isStructTy()) {
    auto sTy = llvm::cast<llvm::StructType>(ty);
    return new PStructTy(sTy);
  } else if (ty->isVectorTy()) {
    auto vTy = llvm::cast<llvm::VectorType>(ty);
    auto eTy = PType::fromLLVMTy(vTy->getElementType());
    auto cnt = vTy->getElementCount().getFixedValue();
    return new PVectorTy(!vTy->isScalableTy(), cnt, eTy);
  } else if (ty->isVoidTy()) {
    return new PVoidTy();
  }
  return new PPlainTy(ty);
}

// ============================================================
// TypePool implementation
// ============================================================

TypePool::TypePool() {
  // Pre-intern the UkTy singleton
  auto uk = make_unique<PUkTy>();
  uk->cachedHash = static_cast<size_t>(TypeID::Uk);
  ukTyCache = static_cast<const PUkTy*>(doIntern(std::move(uk)));

  // Pre-intern the VoidTy singleton
  auto vt = make_unique<PVoidTy>();
  vt->cachedHash = static_cast<size_t>(TypeID::Void);
  voidTyCache = static_cast<const PVoidTy*>(doIntern(std::move(vt)));
}

const PUkTy *TypePool::getUkTy() {
  return ukTyCache;
}

const PVoidTy *TypePool::getVoidTy() {
  return voidTyCache;
}

const PType *TypePool::doIntern(unique_ptr<PType> ty) {
  size_t h = ty->getHash();
  auto &bucket = pool[h];
  for (auto &existing : bucket) {
    if (ty->structureEquals(*existing)) {
      return existing.get();
    }
  }
  bucket.push_back(std::move(ty));
  return bucket.back().get();
}

const PPlainTy *TypePool::getPlainTy(const string &s) {
  auto ty = make_unique<PPlainTy>(s);
  return static_cast<const PPlainTy*>(doIntern(std::move(ty)));
}

const PPlainTy *TypePool::getPlainTyFromLLVM(llvm::Type *ty) {
  auto pty = make_unique<PPlainTy>(ty);
  return static_cast<const PPlainTy*>(doIntern(std::move(pty)));
}

const PPtrTy *TypePool::getPtrTy(const PType *pointee) {
  if (!pointee) pointee = getUkTy();
  auto ty = make_unique<PPtrTy>(pointee);
  return static_cast<const PPtrTy*>(doIntern(std::move(ty)));
}

const PArrayTy *TypePool::getArrayTy(size_t cnt, const PType *element) {
  if (!element) element = getUkTy();
  auto ty = make_unique<PArrayTy>(cnt, element);
  return static_cast<const PArrayTy*>(doIntern(std::move(ty)));
}

const PVectorTy *TypePool::getVectorTy(bool fixed, size_t cnt,
                                        const PType *element) {
  if (!element) element = getUkTy();
  auto ty = make_unique<PVectorTy>(fixed, cnt, element);
  return static_cast<const PVectorTy*>(doIntern(std::move(ty)));
}

const PStructTy *TypePool::getStructTy(const string &name, bool opaque) {
  auto ty = make_unique<PStructTy>(name, opaque);
  return static_cast<const PStructTy*>(doIntern(std::move(ty)));
}

const PStructTy *TypePool::getStructTy(const string &name, bool opaque,
                                        SmallVector<const PType *> elements) {
  auto ty = make_unique<PStructTy>(name, opaque, std::move(elements));
  return static_cast<const PStructTy*>(doIntern(std::move(ty)));
}

const PStructTy *TypePool::getStructTyFromLLVM(llvm::StructType *st) {
  string nm = st->hasName() ? st->getName().str() : "";
  if (st->isOpaque()) {
    return getStructTy(nm, true);
  }
  SmallVector<const PType *> elems;
  for (auto i = 0u; i < st->getNumElements(); i++) {
    elems.push_back(fromLLVMTy(st->getElementType(i)));
  }
  return getStructTy(nm, false, std::move(elems));
}

const PFnTy *TypePool::getFnTy(llvm::Function *F) {
  auto retTy = fromLLVMTy(F->getReturnType());
  SmallVector<const PType *> args;
  for (auto &arg : F->args()) {
    args.push_back(fromLLVMTy(arg.getType()));
  }
  auto ty = make_unique<PFnTy>(F, retTy, std::move(args), F->isVarArg());
  return static_cast<const PFnTy*>(doIntern(std::move(ty)));
}

const PType *TypePool::replaceNestTy(const PType *oldTy,
                                      const PType *newChild, size_t index) {
  if (oldTy->getNestTy(index)->structureEquals(*newChild)) {
    return oldTy;
  }

  if (oldTy->isPtrTy()) {
    return getPtrTy(newChild);
  } else if (oldTy->isArrayTy()) {
    return getArrayTy(oldTy->getElementCnt(), newChild);
  } else if (oldTy->isVectorTy()) {
    auto *vec = static_cast<const PVectorTy*>(oldTy);
    return getVectorTy(vec->isFixed(), oldTy->getElementCnt(), newChild);
  } else if (oldTy->isStructTy()) {
    auto *st = static_cast<const PStructTy*>(oldTy);
    SmallVector<const PType *> elems;
    for (auto i = 0u; i < st->getElementCnt(); i++) {
      if (i == index) {
        elems.push_back(newChild);
      } else {
        elems.push_back(st->getNestTy(i));
      }
    }
    return getStructTy(st->getName(), st->isOpaque(), std::move(elems));
  }
  return oldTy;
}

const PFnTy *TypePool::replaceFnRetTy(const PFnTy *oldFT,
                                       const PType *newRet) {
  if (oldFT->getRetTy()->structureEquals(*newRet)) {
    return oldFT;
  }
  SmallVector<const PType *> args;
  for (auto i = 0u; i < oldFT->getArgCnt(); i++) {
    args.push_back(oldFT->getArgTy(i));
  }
  auto ty = make_unique<PFnTy>(oldFT->getFn(), newRet, std::move(args),
                                oldFT->isVarArg());
  return static_cast<const PFnTy*>(doIntern(std::move(ty)));
}

const PFnTy *TypePool::replaceFnArgTy(const PFnTy *oldFT,
                                       const PType *newArg, size_t index) {
  if (oldFT->getArgTy(index)->structureEquals(*newArg)) {
    return oldFT;
  }
  SmallVector<const PType *> args;
  for (auto i = 0u; i < oldFT->getArgCnt(); i++) {
    if (i == index) {
      args.push_back(newArg);
    } else {
      args.push_back(oldFT->getArgTy(i));
    }
  }
  auto ty = make_unique<PFnTy>(oldFT->getFn(), oldFT->getRetTy(),
                                std::move(args), oldFT->isVarArg());
  return static_cast<const PFnTy*>(doIntern(std::move(ty)));
}

const PType *TypePool::fromLLVMTy(llvm::Type *ty) {
  if (ty->isPointerTy()) {
    return getPtrTy(nullptr);
  } else if (ty->isArrayTy()) {
    auto aTy = llvm::cast<llvm::ArrayType>(ty);
    auto eTy = fromLLVMTy(aTy->getElementType());
    return getArrayTy(aTy->getNumElements(), eTy);
  } else if (ty->isStructTy()) {
    auto sTy = llvm::cast<llvm::StructType>(ty);
    return getStructTyFromLLVM(sTy);
  } else if (ty->isVectorTy()) {
    auto vTy = llvm::cast<llvm::VectorType>(ty);
    auto eTy = fromLLVMTy(vTy->getElementType());
    auto cnt = vTy->getElementCount().getFixedValue();
    return getVectorTy(!vTy->isScalableTy(), cnt, eTy);
  } else if (ty->isVoidTy()) {
    return getVoidTy();
  }
  return getPlainTyFromLLVM(ty);
}

} // namespace ptr