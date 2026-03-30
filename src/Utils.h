#ifndef PTR_TYPE_UTILS_H
#define PTR_TYPE_UTILS_H

#include "PType.h"
#include "llvm/ADT/SetVector.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Instructions.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/Constants.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/Support/Timer.h"
#include "llvm/IR/DebugInfo.h"
#include "llvm/IR/DebugInfoMetadata.h"
#include <iostream>
#include <fstream>
#include <vector>

namespace ptr {

using llvm::SetVector;
using llvm::BasicBlock;
using llvm::DenseMap;
using llvm::Instruction;
using llvm::Value;
using llvm::Function;
using llvm::Module;
using llvm::StringMap;

template <typename T>
class WorkList {
  std::vector<T> list;

public:
  void push(T data) {
    auto it = std::find(list.begin(), list.end(), data);
    if (it != list.end()) {
      return;
    }

    list.push_back(data);
  }

  T pop() {
    assert(list.size() > 0);
    auto ret = list.front();
    list.erase(list.begin());
    return ret;
  }

  bool empty() const { return list.size() == 0; }

  bool contains(T data) {
    auto it = std::find(list.begin(), list.end(), data);
    return it != list.end();
  }
};

struct GlobalValInfo {
  unique_ptr<PType> globalTy;
  SetVector<Function *> fnList;
  bool changed;

  GlobalValInfo() = default;
  GlobalValInfo(const PType *ty) : globalTy(ty->clone()), changed(false) {}
  void updateNestTyCompat(const PType *ty);
  void updateGlobalTyCompat(const PType *ty);
  const PFnTy *getFnTy() const;
  PFnTy *getFnTy() { return PType::cast<PFnTy>(globalTy->getNestTy()); }
  PType *nestTy() { return globalTy->getNestTy(); }
  void updateFnRetTyCompat(const PType *T);
  void updateFnArgTyCompat(const PType *T, size_t index);
};

struct StructInfo {
  unique_ptr<PType> structTy;

  string name() const { return PType::cast<PStructTy>(structTy.get())->getName(); }
  bool opaque() const { return PType::cast<PStructTy>(structTy.get())->isOpaque(); }
  void updateNestTyCompat(const PType *T, size_t index);
};

struct ValTyPair {
  Value *V;
  unique_ptr<PType> T;

  ValTyPair(Value *v, unique_ptr<PType> t);
};

class InstInfo {
  SmallVector<ValTyPair> valTyPair;

public:
  InstInfo() = default;
  const PType *getValTy(Value *V) const;
  PType *getValTy(Value *V);
  void addValTy(Value *V, unique_ptr<PType> T);
  bool updateValTy(Value *V, const PType *T);
  bool updateValTyCompat(Value *V, const PType *T);
  bool updateValNestTy(Value *V, const PType *T);
  bool updateValNestTyCompat(Value *V, const PType *T);
  auto begin() const { return valTyPair.begin(); }
  auto end() const { return valTyPair.end(); }
  int find(Value *V) const;
};

struct BlockInfo {
  SetVector<BasicBlock *> inBlock;
  SetVector<BasicBlock *> outBlock;
  DenseMap<Value *, unique_ptr<PType>> flowValTyMap;

  bool isRetBlock() const { return outBlock.size() == 0u; }
  bool isEntryBlock() const { return inBlock.size() == 0u; }
  void updateFlowValTyCompat(Value *V, const PType *T);
  void updateFlowValTy(Value *V, const PType *T);
  const PType *getFlowValTy(Value *V) const;
};

struct FnInfo {
  WorkList<BasicBlock *> blockWorkList;
  DenseMap<Value *, unique_ptr<PType>> entryValTyMap;

  void updateEntryValTyCompat(BlockInfo &BI);
  void updateEntryValTy(Value *V, const PType *T);
};

class ClibInfo {
  struct FnTy {
    unique_ptr<PType> retTy;
    string name;
    SmallVector<unique_ptr<PType>> argTy;
  };
  StringMap<SmallVector<FnTy>> clibMap;
  DenseMap<const PFnTy *, const FnTy *> signMap;

public:
  ClibInfo();
  bool hasCompatFn(const PFnTy *FT);
  const PType *getRetTy(const PFnTy *FT) const { return signMap.at(FT)->retTy.get(); }
  const PType *getArgTy(const PFnTy *FT, size_t index) const;
  size_t getArgCnt(const PFnTy *FT) const { return signMap.at(FT)->argTy.size(); }
  static unique_ptr<PType> fromLiteralTy(string str);
  string getName(const PFnTy *FT) const { return signMap.at(FT)->name; }
};

struct Statistic {
  unsigned int fnCnt, instCnt, src, detect, correct;
  llvm::TimerGroup moduleTimerGroup{"mol-time", "Module Timing"};
  llvm::TimerGroup fnTimerGroup{"fn-time", "Function Analysis Timing"};

public:
  Statistic() : fnCnt(0), instCnt(0), src(0), detect(0), correct(0) {}
};

}

#endif