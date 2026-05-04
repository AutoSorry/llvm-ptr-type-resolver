#include "Utils.h"

namespace ptr {

// struct: GlobalValInfo

void GlobalValInfo::updateGlobalTyCompat(const PType *ty) {
  if (!ty->complete() || globalTy->equalTo(*ty)) {
    return;
  }
  if (globalTy->compatWith(*ty)) {
    globalTy = ty;
    changed = true;
  }
}

const PFnTy *GlobalValInfo::getFnTy() const {
  return PType::cast<PFnTy>(globalTy->getNestTy());
}

void GlobalValInfo::updateFnRetTyCompat(const PType *T, TypePool &pool) {
  if (!T->complete()) {
    return;
  }
  auto ft = const_cast<PFnTy *>(getFnTy());
  if (ft->getRetTy()->complete()) {
    return;
  }
  auto newFT = pool.replaceFnRetTy(ft, T);
  if (newFT != ft) {
    this->globalTy = pool.replaceNestTy(this->globalTy, newFT);
    changed = true;
  }
}

void GlobalValInfo::updateFnArgTyCompat(const PType *T, size_t index,
                                         TypePool &pool) {
  if (!T->complete()) {
    return;
  }
  auto ft = const_cast<PFnTy *>(getFnTy());
  if (index < ft->getArgCnt() && ft->getArgTy(index)->complete()) {
    return;
  }
  auto newFT = pool.replaceFnArgTy(ft, T, index);
  if (newFT != ft) {
    this->globalTy = pool.replaceNestTy(this->globalTy, newFT);
    changed = true;
  }
}

// class: StructInfo

void StructInfo::updateNestTyCompat(const PType *T, size_t index,
                                     TypePool &pool) {
  if (!T->complete()) {
    return;
  }
  auto oldNest = structTy->getNestTy(index);
  if (oldNest->compatWith(*T)) {
    auto newST = pool.replaceNestTy(structTy, T, index);
    if (newST != structTy) {
      structTy = newST;
    }
  }
}

// class: ValTyPair

ValTyPair::ValTyPair(llvm::Value *v, const PType *t) : V(v), T(t) {}

// class: InstInfo

int InstInfo::find(Value *V) const {
  for (auto i = 0u; i < valTyPair.size(); i++) {
    if (valTyPair[i].V == V) {
      return i;
    }
  }
  return -1;
}

const PType *InstInfo::getValTy(llvm::Value *V) const {
  int index = this->find(V);
  return index < 0 ? nullptr : valTyPair[index].T;
}

void InstInfo::addValTy(llvm::Value *V, const PType *T) {
  if (this->find(V) < 0) {
    valTyPair.push_back(ValTyPair(V, T));
  }
}

bool InstInfo::updateValTyCompat(Value *V, const PType *T) {
  auto index = this->find(V);
  if (index < 0) {
    return false;
  }
  auto &tyInPair = valTyPair[index].T;
  if (!T->complete() || tyInPair->equalTo(*T) || tyInPair->complete()) {
    return false;
  }
  if (tyInPair->compatWith(*T)) {
    tyInPair = T;
    return true;
  }
  return false;
}

bool InstInfo::updateValNestTyCompat(Value *V, const PType *T,
                                      TypePool &pool) {
  auto index = this->find(V);
  if (index < 0) {
    return false;
  }
  auto &tyInPair = valTyPair[index].T;
  if (!T->complete() || tyInPair->getNestTy()->equalTo(*T) ||
      tyInPair->complete()) {
    return false;
  }
  if (tyInPair->getNestTy()->compatWith(*T)) {
    auto newTy = pool.replaceNestTy(tyInPair, T);
    if (newTy != tyInPair) {
      tyInPair = newTy;
      return true;
    }
  }
  return false;
}

// struct: BlockInfo

void BlockInfo::updateFlowValTyCompat(Value *V, const PType *T) {
  auto it = flowValTyMap.find(V);
  if (it == flowValTyMap.end()) {
    flowValTyMap[V] = T;
    return;
  }

  if (!T->complete() || it->second->equalTo(*T) || it->second->complete()) {
    return;
  }
  if (it->second->compatWith(*T)) {
    it->second = T;
  }
}

void BlockInfo::updateFlowValTy(Value *V, const PType *T) {
  auto it = flowValTyMap.find(V);
  if (it == flowValTyMap.end()) {
    flowValTyMap[V] = T;
    return;
  }

  if (!T->complete() || it->second->equalTo(*T) || it->second->complete()) {
    return;
  }
  it->second = T;
}

const PType *BlockInfo::getFlowValTy(Value *V) const {
  auto it = flowValTyMap.find(V);
  if (it != flowValTyMap.end()) {
    return it->second;
  }
  return nullptr;
}

// struct: FnInfo

bool FnInfo::updateEntryValTyCompat(BlockInfo &BI) {
  bool changed = false;
  for (auto &entry : BI.flowValTyMap) {
    auto V = entry.first;
    auto T = entry.second;
    auto it = entryValTyMap.find(V);

    if (it == entryValTyMap.end()) {
      entryValTyMap[V] = T;
      changed = true;
      continue;
    }

    if (!T->complete() || it->second->equalTo(*T) || it->second->complete()) {
      continue;
    }
    if (it->second->compatWith(*T)) {
      it->second = T;
      changed = true;
    }
  }
  return changed;
}

void FnInfo::updateEntryValTy(Value *V, const PType *T) {
  auto it = entryValTyMap.find(V);
  if (it == entryValTyMap.end()) {
    entryValTyMap[V] = T;
    return;
  }

  if (!T->complete() || it->second->equalTo(*T)) {
    return;
  }
  it->second = T;
}

// class: ClibFn

ClibInfo::ClibInfo(TypePool &p) : pool(p) {
  std::ifstream file("../resource/clib.txt");
  string line;

  while (std::getline(file, line)) {
    string str = "";
    int cnt = 0;
    FnTy F;
    for (auto i = 0u; i < line.size(); i++) {
      char c = line[i];
      if (c == ',') {
        if (cnt == 0) {
          F.retTy = fromLiteralTy(str);
        } else if (cnt == 1) {
          F.name = str;
        } else {
          F.argTy.push_back(fromLiteralTy(str));
        }
        cnt++;
        str = "";
        continue;
      }

      if (isblank(c)) {
        continue;
      }

      str = str + c;
    }

    if (str != "") {
      if (cnt == 0) {
        F.retTy = fromLiteralTy(str);
      } else if (cnt == 1) {
        F.name = str;
      } else {
        F.argTy.push_back(fromLiteralTy(str));
      }
    }

    clibMap[F.name].push_back(std::move(F));
  }
}

bool ClibInfo::hasCompatFn(const PFnTy *FT) {
  if (clibMap.contains(FT->getName())) {
    auto &CFV = clibMap.at(FT->getName());
    for (auto i = 0u; i < CFV.size(); i++) {
      auto &CF = CFV[i];
      bool flag = true;
      if (!(FT->getRetTy()->compatWith(*CF.retTy) ||
            CF.retTy->compatWith(*FT->getRetTy()) ||
            CF.retTy->equalTo(*FT->getRetTy()))) {
        flag = false;
      }

      if (flag && FT->getArgCnt() != CF.argTy.size()) {
        flag = false;
      }

      if (flag) {
        for (auto j = 0u; j < CF.argTy.size(); j++) {
          if (!(FT->getArgTy(j)->compatWith(*CF.argTy[j]) ||
                CF.argTy[j]->compatWith(*FT->getArgTy(j)) ||
                CF.argTy[j]->equalTo(*FT->getArgTy(j)))) {
            flag = false;
          }
        }
      }

      if (flag) {
        signMap[FT] = &CF;
        return true;
      }
    }
  }

  return false;
}

const PType *ClibInfo::fromLiteralTy(string str) {
  if (str == "int") {
    return pool.getPlainTy("i32");
  } else if (str == "char") {
    return pool.getPlainTy("i8");
  } else if (str == "FILE" || str == "tm" || str == "lconv") {
    return pool.getStructTy("struct." + str, true);
  } else if (str == "void") {
    // void is only valid as a function return type, never as pointer pointee
    return pool.getVoidTy();
  } else if (str == "double" || str == "float") {
    return pool.getPlainTy(str);
  } else if (str == "_Decimal32") {
    return pool.getPlainTy("float");
  } else if (str == "_Decimal64") {
    return pool.getPlainTy("double");
  } else if (str == "_Decimal128") {
    return pool.getPlainTy("fp128");
  } else if (str == "__bool__") {
    return pool.getPlainTy("i1");
  } else if (str == "long" || str == "long_int" || str == "size_t" ||
             str == "time_t" || str == "time64_t" || str == "clock_t" ||
             str == "unsigned_long_int") {
    return pool.getPlainTy("i64");
  } else if (str == "unsigned" || str == "wint_t" || str == "wchar_t" ||
             str == "nl_item") {
    return pool.getPlainTy("i32");
  } else if (str == "va_list" || str == "nl_catd") {
    return pool.getPtrTy(pool.getUkTy());
  } else {
    if (str[str.size() - 1] == '*') {
      auto pointee = str.substr(0, str.size() - 1);
      // void* should be treated as uk* — void should never appear as pointee
      if (pointee == "void") {
        return pool.getPtrTy(pool.getUkTy());
      }
      return pool.getPtrTy(fromLiteralTy(pointee));
    } else {
      return pool.getUkTy();
    }
  }
}

const PType *ClibInfo::getArgTy(const PFnTy *FT, size_t index) const {
  auto FI = signMap.at(FT);
  if (index >= FI->argTy.size()) {
    return nullptr;
  }
  return FI->argTy[index];
}

}