#ifndef PTR_TYPE_CHECKER_H
#define PTR_TYPE_CHECKER_H

#include "Utils.h"
#include "Analyzer.h"
#include "llvm/BinaryFormat/Dwarf.h"

namespace ptr {

class Checker {
  const Analyzer *AZ;
  Statistic *ST;

  void checkFn(Function *F);
  void checkBlock(BasicBlock *B);
  void checkInst(Instruction *I);
  bool checkType(Instruction *I, Value *V, llvm::DIType *T);
  string fromDIType(llvm::DIType *T);

public:
  Checker(const Analyzer *az, Statistic *st) : AZ(az), ST(st) {}
  void checkModule(Module *M);

};

}

#endif