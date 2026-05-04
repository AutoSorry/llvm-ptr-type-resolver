#ifndef PTR_TYPE_H
#define PTR_TYPE_H

#include <string>
#include <memory>
#include <vector>
#include "llvm/IR/Type.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/IR/Function.h"
#include "llvm/ADT/DenseMap.h"

namespace ptr {

using std::unique_ptr;
using std::make_unique;
using std::string;
using llvm::SmallVector;
using llvm::Function;
using std::vector;
using llvm::DenseMap;

// Forward declare TypePool
class TypePool;

enum TypeID { Uk, Void, Plain, Ptr, Array, Struct, Vector, Fn };

// ============================================================
// PType — Immutable base class for type representations
// ============================================================

class PType {
  friend class TypePool;

protected:
  TypeID id;
  mutable size_t cachedHash;
  mutable string toStringCache;
  mutable bool toStringCached;

  PType()
    : id(TypeID::Uk), cachedHash(0), toStringCached(false) {}

public:
  PType(const PType &) = delete;
  PType &operator=(const PType &) = delete;
  virtual ~PType() = default;

  // toString() is now non-virtual with caching.
  // Subclasses override computeToString() instead.
  const string &toString() const {
    if (toStringCached) return toStringCache;
    toStringCache = computeToString();
    toStringCached = true;
    return toStringCache;
  }
  virtual string computeToString() const;
  virtual size_t getHash() const;
  virtual bool structureEquals(const PType &other) const;
  virtual bool hasNestTy() const { return false; }
  virtual const PType *getNestTy(size_t = 0) const { return nullptr; }
  virtual bool compatWith(const PType &) const { return false; }
  virtual bool complete() const { return false; }
  virtual bool isOpaque() const { return false; }
  virtual size_t getElementCnt() const { return 0u; }

  // With type pooling, structural equality = pointer equality
  // equalTo just does pointer comparison (O(1))
  bool equalTo(const PType &ty) const { return this == &ty; }

  // Immutable: clone returns this (no copy needed)
  const PType *clone() const { return this; }

  // These are deleted in immutable design; callers must use TypePool instead.
  // Kept as deleted base with redirection to clarify intent.
  bool updateNestTy(const PType *, size_t = 0) { return false; }

  bool isPlainTy() const { return id == TypeID::Plain; }
  bool isVoidTy()  const { return id == TypeID::Void; }
  bool isPtrTy()   const { return id == TypeID::Ptr; }
  bool isArrayTy() const { return id == TypeID::Array; }
  bool isStructTy() const { return id == TypeID::Struct; }
  bool isVectorTy() const { return id == TypeID::Vector; }
  bool isUkTy()    const { return id == TypeID::Uk; }
  bool isFnTy()    const { return id == TypeID::Fn; }

  // Hasher/equality for use in DenseMap
  static const PType *fromLLVMTy(llvm::Type *ty);
  template <typename T> static const T *cast(const PType *ptr) {
    return static_cast<const T *>(ptr);
  }
};

// ============================================================
// PUkTy — Unknown type (incomplete, placeholder during resolution)
// ============================================================

class PUkTy : public PType {
public:
  PUkTy() { id = TypeID::Uk; }
  string computeToString() const override { return "i8"; }
  bool compatWith(const PType &ty) const override { return !ty.isUkTy(); }
  bool structureEquals(const PType &other) const override;
  size_t getHash() const override;
};

// ============================================================
// PVoidTy — Void type (complete, used for void return types)
// ============================================================

class PVoidTy : public PType {
public:
  PVoidTy() { id = TypeID::Void; }
  string computeToString() const override { return "void"; }
  bool complete() const override { return true; }
  bool compatWith(const PType &ty) const override;
  bool structureEquals(const PType &other) const override;
  size_t getHash() const override;
};

// ============================================================
// PPlainTy
// ============================================================

class PPlainTy : public PType {
  string plainTy;

public:
  PPlainTy(llvm::Type *ty);
  explicit PPlainTy(string ty) : plainTy(ty) { id = TypeID::Plain; }
  const string &getPlainTy() const { return plainTy; }
  string computeToString() const override { return plainTy; }
  bool complete() const override { return true; }
  bool structureEquals(const PType &other) const override;
  size_t getHash() const override;
  bool compatWith(const PType &ty) const override;
};

// ============================================================
// PPtrTy — Immutable pointer type (stores const PType*)
// ============================================================

class PPtrTy : public PType {
  const PType *pointeeTy;

public:
  explicit PPtrTy(const PType *pointee);
  const PType *getPointeeTy() const { return pointeeTy; }
  bool hasNestTy() const override { return true; }
  const PType *getNestTy(size_t = 0) const override { return pointeeTy; }
  bool complete() const override { return pointeeTy->complete(); }
  string computeToString() const override;
  bool structureEquals(const PType &other) const override;
  size_t getHash() const override;
  bool compatWith(const PType &ty) const override;
};

// ============================================================
// PArrayTy — Immutable array type
// ============================================================

class PArrayTy : public PType {
  const PType *elementTy;
  size_t elementCnt;

public:
  PArrayTy(size_t cnt, const PType *element);
  size_t getElementCnt() const override { return elementCnt; }
  const PType *getElementType() const { return elementTy; }
  bool hasNestTy() const override { return true; }
  const PType *getNestTy(size_t = 0) const override { return elementTy; }
  bool complete() const override { return elementTy->complete(); }
  string computeToString() const override;
  bool structureEquals(const PType &other) const override;
  size_t getHash() const override;
  bool compatWith(const PType &ty) const override;
};

// ============================================================
// PVectorTy — Immutable vector type
// ============================================================

class PVectorTy : public PType {
  const PType *elementTy;
  size_t elementCnt;
  bool fixed;

public:
  PVectorTy(bool fixed_, size_t cnt, const PType *element);
  size_t getElementCnt() const override { return elementCnt; }
  bool isFixed() const { return fixed; }
  const PType *getElementType() const { return elementTy; }
  bool hasNestTy() const override { return true; }
  const PType *getNestTy(size_t = 0) const override { return elementTy; }
  bool complete() const override { return elementTy->complete(); }
  string computeToString() const override;
  bool structureEquals(const PType &other) const override;
  size_t getHash() const override;
  bool compatWith(const PType &ty) const override;
};

// ============================================================
// PStructTy — Immutable struct type
// ============================================================

class PStructTy : public PType {
  string name;
  bool opaque;
  SmallVector<const PType *> elementTy;

public:
  PStructTy(string _name, bool _opaque = true);
  PStructTy(string _name, bool _opaque, SmallVector<const PType *> elems);
  explicit PStructTy(llvm::StructType *st);

  const string &getName() const { return name; }
  bool hasName() const { return name != ""; }
  bool isOpaque() const override { return opaque; }
  size_t getElementCnt() const override { return elementTy.size(); }
  const PType *getElementType(size_t idx) const { return elementTy[idx]; }
  bool hasNestTy() const override { return true; }
  const PType *getNestTy(size_t index = 0) const override;
  bool complete() const override;
  string computeToString() const override;
  bool structureEquals(const PType &other) const override;
  size_t getHash() const override;
  bool compatWith(const PType &ty) const override;
};

// ============================================================
// PFnTy — Immutable function type
// ============================================================

class PFnTy : public PType {
  llvm::Function *fn;
  const PType *retTy;
  SmallVector<const PType *> argTy;
  string name;
  bool varArg;

public:
  PFnTy(llvm::Function *F, const PType *ret, SmallVector<const PType *> args, bool var);
  // Not copyable — use TypePool to create variants
  PFnTy(const PFnTy &) = delete;

  Function *getFn() const { return fn; }
  const string &getName() const { return name; }
  const PType *getRetTy() const { return retTy; }
  const PType *getArgTy(size_t index) const { return argTy[index]; }
  size_t getArgCnt() const { return argTy.size(); }
  bool isVarArg() const { return varArg; }
  bool complete() const override { return true; }
  string computeToString() const override;
  bool structureEquals(const PType &other) const override;
  size_t getHash() const override;

  // Not mutable; use TypePool::replaceFnRetTy / replaceFnArgTy
  bool updateRetTy(const PType *) { return false; }
  bool updateArgTy(const PType *, size_t) { return false; }
};

// ============================================================
// TypePool — Interned type factory
// ============================================================

class TypePool {
  // Hash → bucket of interned types
  using PoolBucket = vector<unique_ptr<PType>>;
  DenseMap<size_t, PoolBucket> pool;

  // Special cached singletons
  const PUkTy *ukTyCache;
  const PVoidTy *voidTyCache;

  // Internal helper: compute hash and toString, then insert into pool
  const PType *doIntern(unique_ptr<PType> ty);

public:
  TypePool();
  ~TypePool() = default;

  // Default singletons
  const PUkTy *getUkTy();
  const PVoidTy *getVoidTy();

  // Factory: construct + intern
  const PPlainTy *getPlainTy(const string &s);
  const PPlainTy *getPlainTyFromLLVM(llvm::Type *ty);
  const PPtrTy *getPtrTy(const PType *pointee);
  const PArrayTy *getArrayTy(size_t cnt, const PType *element);
  const PVectorTy *getVectorTy(bool fixed, size_t cnt, const PType *element);
  const PStructTy *getStructTy(const string &name, bool opaque);
  const PStructTy *getStructTy(const string &name, bool opaque,
                               SmallVector<const PType *> elements);
  const PStructTy *getStructTyFromLLVM(llvm::StructType *st);
  const PFnTy *getFnTy(llvm::Function *F);

  // "Mutation" via reconstruction: build new type with replaced child
  const PType *replaceNestTy(const PType *oldTy, const PType *newChild, size_t index = 0);
  const PFnTy *replaceFnRetTy(const PFnTy *oldFT, const PType *newRet);
  const PFnTy *replaceFnArgTy(const PFnTy *oldFT, const PType *newArg, size_t index);

  // Convert from LLVM type
  const PType *fromLLVMTy(llvm::Type *ty);
};

// Hash combine utility
inline size_t hashCombine(size_t seed, size_t val) {
  return seed ^ (val + 0x9e3779b9 + (seed << 6) + (seed >> 2));
}

} // namespace ptr

// Specialize DenseMapInfo for const ptr::PType*
namespace llvm {
  template<> struct DenseMapInfo<const ptr::PType*> {
    static inline const ptr::PType *getEmptyKey() {
      return reinterpret_cast<const ptr::PType*>(-1);
    }
    static inline const ptr::PType *getTombstoneKey() {
      return reinterpret_cast<const ptr::PType*>(-2);
    }
    static unsigned getHashValue(const ptr::PType *Val) {
      return Val ? static_cast<unsigned>(Val->getHash()) : 0;
    }
    static bool isEqual(const ptr::PType *LHS, const ptr::PType *RHS) {
      return LHS == RHS;
    }
  };
}

#endif