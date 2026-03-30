#include "Utils.h"

namespace ptr {

// struct: GlobalValInfo

void GlobalValInfo::updateNestTyCompat(const PType * ty) {
  if (!ty->complete() || globalTy->getNestTy()->equalTo(*ty)) {
    return;
  }
  if (globalTy->getNestTy()->compatWith(*ty)) {
    changed |= globalTy->updateNestTy(ty);
  }
}

void GlobalValInfo::updateGlobalTyCompat(const PType *ty) {
  if (!ty->complete() || globalTy->equalTo(*ty)) {
    return;
  }
  if (globalTy->compatWith(*ty)) {
    globalTy = ty->clone();
    changed = true;
  }
}

const PFnTy *GlobalValInfo::getFnTy() const {
  return PType::cast<PFnTy>(globalTy->getNestTy());
}

void GlobalValInfo::updateFnRetTyCompat(const PType *T) {
  if (!T->complete()) {
    return;
  }
  changed |= this->getFnTy()->updateRetTy(T);
}

void GlobalValInfo::updateFnArgTyCompat(const PType *T, size_t index) {
  if (!T->complete()) {
    return;
  }
  changed |= this->getFnTy()->updateArgTy(T, index);
}

// class: StructInfo

void StructInfo::updateNestTyCompat(const PType *T, size_t index) {
  if (!T->complete()) {
    return;
  }
  if (structTy->getNestTy(index)->compatWith(*T)) {
    structTy->updateNestTy(T, index);
  }
}

// class: ValTyPair

ValTyPair::ValTyPair(llvm::Value *v, unique_ptr<PType> t) : V(v) {
  T = std::move(t);
}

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
  return index < 0 ? nullptr : valTyPair[index].T.get();
}

PType *InstInfo::getValTy(llvm::Value *V) {
  int index = this->find(V);
  return index < 0 ? nullptr : valTyPair[index].T.get();
}

void InstInfo::addValTy(llvm::Value *V, unique_ptr<PType> T) {
  if (this->find(V) < 0) {
    valTyPair.push_back(ValTyPair(V, std::move(T)));
  }
}

bool InstInfo::updateValTy(Value *V, const PType *T) {
  auto index = this->find(V);
  if (index < 0) {
    return false;
  }
  auto &tyInPair = valTyPair[index].T;
  if (!T->complete() || tyInPair->equalTo(*T)) {
    return false;
  }
  if (tyInPair->isPtrTy() && tyInPair->getNestTy()->isArrayTy() && T->isPtrTy()) {
    if (tyInPair->getNestTy()->getNestTy()->equalTo(*T->getNestTy())) {
      return false;
    }
  }
  tyInPair = T->clone();
  return true;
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
    tyInPair = T->clone();
    return true;
  }
  return false;
}

bool InstInfo::updateValNestTyCompat(Value *V, const PType *T) {
  auto index = this->find(V);
  if (index < 0) {
    return false;
  }
  auto &tyInPair = valTyPair[index].T;
  if (!T->complete() || tyInPair->getNestTy()->equalTo(*T) || tyInPair->complete()) {
    return false;
  }
  if (tyInPair->getNestTy()->compatWith(*T)) {
    return tyInPair->updateNestTy(T);
  }
  return false;
}

bool InstInfo::updateValNestTy(Value *V, const PType *T) {
  auto index = this->find(V);
  if (index < 0) {
    return false;
  }
  auto &tyInPair = valTyPair[index].T;
  if (!T->complete() || tyInPair->getNestTy()->equalTo(*T)) {
    return false;
  }
  return tyInPair->updateNestTy(T);
}

// struct: BlockInfo

void BlockInfo::updateFlowValTyCompat(Value *V, const PType *T) {
  auto it = flowValTyMap.find(V);
  if (it == flowValTyMap.end()) {
    flowValTyMap[V] = T->clone();
    return;
  }

  if (!T->complete() || it->second->equalTo(*T) || it->second->complete()) {
    return;
  }
  if (it->second->compatWith(*T)) {
    it->second = T->clone();
  }
}

void BlockInfo::updateFlowValTy(Value *V, const PType *T) {
  auto it = flowValTyMap.find(V);
  if (it == flowValTyMap.end()) {
    flowValTyMap[V] = T->clone();
    return;
  }

  if (!T->complete() || it->second->equalTo(*T)) {
    return;
  }
  it->second = T->clone();
}

const PType *BlockInfo::getFlowValTy(Value *V) const {
  auto it = flowValTyMap.find(V);
  if (it != flowValTyMap.end()) {
    return it->second.get();
  }
  return nullptr;
}

// struct: FnInfo

void FnInfo::updateEntryValTyCompat(BlockInfo &BI) {
  for (auto &entry : BI.flowValTyMap) {
    auto V = entry.first;
    auto &T = entry.second;
    auto it = entryValTyMap.find(V);

    if (it == entryValTyMap.end()) {
      entryValTyMap[V] = T->clone();
      continue;
    }

    if (!T->complete() || it->second->equalTo(*T) || it->second->complete()) {
      continue;
    }
    if (it->second->compatWith(*T)) {
      it->second = T->clone();
    }
  }
}

void FnInfo::updateEntryValTy(Value *V, const PType *T) {
  auto it = entryValTyMap.find(V);
  if (it == entryValTyMap.end()) {
    entryValTyMap[V] = T->clone();
    return;
  }

  if (!T->complete() || it->second->equalTo(*T)) {
    return;
  }
  it->second = T->clone();
}

// class: ClibFn

ClibInfo::ClibInfo() {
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
    llvm::errs() << "clib fn: " << FT->getName() << "\n";
    auto &CFV = clibMap.at(FT->getName());
    for (auto i = 0u; i < CFV.size(); i++) {
      auto &CF = CFV[i];
      bool flag = true;
      if (!(FT->getRetTy()->compatWith(*CF.retTy.get()) || CF.retTy->compatWith(*FT->getRetTy()) || CF.retTy->equalTo(*FT->getRetTy()))) {
        flag = false;
        llvm::errs() << "  ret false\n";
      }

      if (flag && FT->getArgCnt() != CF.argTy.size()) {
        flag = false;
        llvm::errs() << "  argc false\n";
      }

      if (flag) {
        for (auto j = 0u; j < CF.argTy.size(); j++) {
          if (!(FT->getArgTy(j)->compatWith(*CF.argTy[j].get()) || CF.argTy[j]->compatWith(*FT->getArgTy(j)) || CF.argTy[j]->equalTo(*FT->getArgTy(j)))) {
            flag = false;
            llvm::errs() << "  arg" << j << " false\n";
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

unique_ptr<PType> ClibInfo::fromLiteralTy(string str) {
  if (str == "int") {
    return make_unique<PPlainTy>("i32");
  } else if (str == "char" || str == "FILE") {
    return make_unique<PPlainTy>("i8");
  } else if (str == "void") {
    return make_unique<PUkTy>();
  } else if (str == "double" || str == "float") {
    return make_unique<PPlainTy>(str);
  } else if (str == "_Decimal32") {
    return make_unique<PPlainTy>("float");
  } else if (str == "_Decimal64") {
    return make_unique<PPlainTy>("double");
  } else if (str == "_Decimal128") {
    return make_unique<PPlainTy>("fp128");
  } else {
    if (str[str.size() - 1] == '*') {
      auto pointee = str.substr(0, str.size() - 1);
      return make_unique<PPtrTy>(fromLiteralTy(pointee));
    } else {
      return make_unique<PUkTy>();
    }
  }
}

const PType *ClibInfo::getArgTy(const PFnTy *FT, size_t index) const {
  auto FI = signMap.at(FT);
  if (index >= FI->argTy.size()) {
    return nullptr;
  }
  return FI->argTy[index].get();
}

}