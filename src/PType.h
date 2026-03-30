#ifndef PTR_TYPE_H
#define PTR_TYPE_H

#include <string>
#include <memory>
#include "llvm/IR/Type.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/IR/Function.h"

namespace ptr {

using std::unique_ptr;
using std::make_unique;
using std::string;
using llvm::SmallVector;
using llvm::Function;

enum TypeID { Uk, Void, Plain, Ptr, Array, Struct, Vector, Fn };

class PType {
protected:
  TypeID id;

public:
  PType() = default;
  virtual string toString() const = 0;
  virtual ~PType() = default;
  virtual bool hasNestTy() const { return false; }
  virtual PType *getNestTy(size_t = 0) const { return nullptr; }
  virtual bool updateNestTy(const PType *, size_t = 0) { return false; }
  virtual bool isFnPtr() const { return false; }
  virtual bool compatWith(const PType&) const { return false; }
  virtual bool complete() const { return false; }
  virtual unique_ptr<PType> clone() const = 0;
  virtual size_t getElementCnt() const { return 0u; }

  bool isPlainTy() const { return id == TypeID::Plain; }
  bool isPtrTy() const { return id == TypeID::Ptr; }
  bool isArrayTy() const { return id == TypeID::Array; }
  bool isStructTy() const { return id == TypeID::Struct; }
  bool isVectorTy() const { return id == TypeID::Vector; }
  bool isUkTy() const { return id == TypeID::Uk; }
  bool isFnTy() const { return id == TypeID::Fn; }
  bool isVoidTy() const { return id == TypeID::Void; }
  bool equalTo(const PType& ty) const { return toString() == ty.toString(); }

  static unique_ptr<PType> fromLLVMTy(llvm::Type *ty);
  template <typename T> static T *cast(PType *ptr) { return static_cast<T *>(ptr); }
  template <typename T> static const T *cast(const PType *ptr) { return static_cast<const T *>(ptr); }
};

class PUkTy : public PType {
public:
  PUkTy() { id = TypeID::Uk; }
  string toString() const override { return "uk"; }
  unique_ptr<PType> clone() const override { return make_unique<PUkTy>(); }
  bool compatWith(const PType& ty) const override { return !ty.isUkTy(); }
};

class PVoidTy : public PType {
public:
  PVoidTy() { id = TypeID::Void; }
  string toString() const override { return "void"; }
  unique_ptr<PType> clone() const override { return make_unique<PVoidTy>(); }
};

class PPlainTy : public PType {
  string plainTy;

public:
  PPlainTy(llvm::Type *ty);
  PPlainTy(string ty) : plainTy(ty) { id = TypeID::Plain; }
  string toString() const override { return plainTy; }
  bool complete() const override { return true; }
  unique_ptr<PType> clone() const override { return make_unique<PPlainTy>(plainTy); }
};

class PPtrTy : public PType {
  unique_ptr<PType> pointeeTy;

public:
  PPtrTy(unique_ptr<PType> ty = nullptr);
  string toString() const override { return pointeeTy->toString() + "*"; }
  bool hasNestTy() const override { return true; }
  PType *getNestTy(size_t = 0) const override { return pointeeTy.get(); }
  bool updateNestTy(const PType *ty, size_t = 0) override;
  bool complete() const override { return pointeeTy->complete(); }
  unique_ptr<PType> clone() const override;
  bool isFnPtr() const override { return pointeeTy->isFnTy(); }
  bool compatWith(const PType& ty) const override;
};

class PArrayTy : public PType {
  unique_ptr<PType> elementTy;
  size_t elementCnt;

public:
  PArrayTy(size_t cnt, unique_ptr<PType> ty = nullptr);
  string toString() const override;
  bool hasNestTy() const override { return true; }
  PType *getNestTy(size_t = 0) const override { return elementTy.get(); }
  bool updateNestTy(const PType *ty, size_t = 0) override;
  bool complete() const override { return elementTy->complete(); }
  unique_ptr<PType> clone() const override;
  bool compatWith(const PType& ty) const override;
  size_t getElementCnt() const override { return elementCnt; }
};

class PStructTy : public PType {
  string name;
  bool opaque;
  SmallVector<unique_ptr<PType>> elementTy;

public:
  PStructTy(string _name, bool _opaque = true) : name(_name), opaque(_opaque) {}
  PStructTy(llvm::StructType *st);
  string toString() const override;
  bool hasNestTy() const override { return true; }
  PType *getNestTy(size_t index = 0) const override;
  bool updateNestTy(const PType *ty, size_t index = 0) override;
  bool complete() const override;
  unique_ptr<PType> clone() const override;
  bool compatWith(const PType& ty) const override;
  size_t getElementCnt() const override { return elementTy.size(); }
  bool hasName() const { return name != ""; }
  string getName() const { return name; }
  bool isOpaque() const { return opaque; }
};

class PVectorTy : public PType {
  unique_ptr<PType> elementTy;
  size_t elementCnt;
  bool fixed;

public:
  PVectorTy(bool fixed, size_t cnt, unique_ptr<PType> ty = nullptr);
  string toString() const override;
  bool hasNestTy() const override { return true; }
  PType *getNestTy(size_t = 0) const override { return elementTy.get(); }
  bool updateNestTy(const PType *ty, size_t = 0) override;
  bool complete() const override { return elementTy->complete(); }
  unique_ptr<PType> clone() const override;
  bool compatWith(const PType& ty) const override;
  size_t getElementCnt() const override { return elementCnt; }
};

class PFnTy : public PType {
  llvm::Function *fn;
  unique_ptr<PType> retTy;
  SmallVector<unique_ptr<PType>> argTy;
  string name;
  bool varArg;

public:
  PFnTy(llvm::Function *F);
  PFnTy(const PFnTy& ty);
  string toString() const override;
  bool complete() const override { return true; }
  unique_ptr<PType> clone() const override;
  const PType *getRetTy() const { return retTy.get(); }
  const PType *getArgTy(size_t index) const { return argTy[index].get(); }
  Function *getFn() const { return fn; }
  bool isVarArg() const { return varArg; }
  bool updateRetTy(const PType *T);
  bool updateArgTy(const PType *T, size_t index);
  string getName() const { return name; }
  size_t getArgCnt() const { return argTy.size(); }
};

};

#endif