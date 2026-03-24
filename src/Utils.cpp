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
  if (index < 0 || llvm::isa<llvm::ConstantPointerNull>(V)) {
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

bool InstInfo::updateValNestTy(Value *V, const PType *T) {
  auto index = this->find(V);
  if (index < 0 || llvm::isa<llvm::ConstantPointerNull>(V)) {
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
  auto &tyInFlow = flowValTyMap[V];
  if (tyInFlow == nullptr) {
    tyInFlow = T->clone();
    return;
  }
  if (!T->complete() || tyInFlow->equalTo(*T) || tyInFlow->complete()) {
    return;
  }
  if (tyInFlow->compatWith(*T)) {
    tyInFlow = T->clone();
  }
}

void BlockInfo::updateFlowValTy(Value *V, const PType *T) {
  auto &tyInFlow = flowValTyMap[V];
  if (tyInFlow == nullptr) {
    tyInFlow = T->clone();
    return;
  }
  if (!T->complete() || tyInFlow->equalTo(*T)) {
    return;
  }
  tyInFlow = T->clone();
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
    auto &tyInFn = entryValTyMap[V];
    if (tyInFn == nullptr) {
      tyInFn = T->clone();
      continue;
    }
    if (!T->complete() || tyInFn->equalTo(*T) || tyInFn->complete()) {
      continue;
    }
    if (tyInFn->compatWith(*T)) {
      tyInFn = T->clone();
    }
  }
}

void FnInfo::updateEntryValTy(Value *V, const PType *T) {
  auto &tyInFn = entryValTyMap[V];
  if (tyInFn == nullptr) {
    tyInFn = T->clone();
    return;
  }
  if (!T->complete() || tyInFn->equalTo(*T)) {
    return;
  }
  tyInFn = T->clone();
}

// class: ClibFn

ClibInfo::ClibInfo() {
  std::string text = "void abort void;int abs int;double acos double;char* asctime tm*;char* asctime_r tm* char*;double asin double;void assert int;double atan double;double atan2 double double;double atof char*;int atoi char*;int atol char*;void* bsearch void* void* size_t size_t int void*;wint_t btowc int;void* calloc size_t size_t;int catclose nl_catd;char* catgets nl_catd int int char*;nl_catd catopen char* int;double ceil double;void clearerr FILE*;clock_t clock void;double cos double;double cosh double;char* ctime time_t*;char* ctime64 time64_t*;char* ctime_r time_t* char*;char* ctime64_r time64_t* char*;double difftime time_t time_t;double difftime64 time64_t time64_t;div_t div int int;double erf double;double erfc double;void exit int;double exp double;double fabs double;int fclose FILE*;FILE* fdopen int char*;int feof FILE*;int ferror FILE*;int fflush FILE*;int fgetc FILE*;int fgetpos FILE* fpos_t*;char* fgets char* int FILE*;wint_t fgetwc FILE*;wchar_t* fgetws wchar_t* int FILE*;int fileno FILE*;double floor double;double fmod double double;FILE* fopen char* char*;int fprintf FILE* char*;int fputc int FILE*;int fputs char* FILE*;wint_t fputwc wchar_t FILE*;int fputws wchar_t* FILE*;size_t fread void* size_t size_t FILE*;void free void*;FILE* freopen char* char* FILE*;double frexp double int*;int fscanf FILE* char*;int fseek FILE* int int;int fsetpos FILE* fpos_t*;int ftell FILE*;int fwide FILE* int;int fwprintf FILE* wchar_t*;size_t fwrite void* size_t size_t FILE*;int fwscanf FILE* wchar_t*;double gamma double;int getc FILE*;int getchar void;char* getenv char*;char* gets char*;wint_t getwc FILE*;wint_t getwchar void;tm* gmtime time_t*;tm* gmtime64 time64_t*;tm* gmtime_r time_t* tm*;tm* gmtime64_r time64_t* tm*;double hypot double double;int isalnum int;int isalpha int;int isascii int;int isblank int;int iscntrl int;int isdigit int;int isgraph int;int islower int;int isprint int;int ispunct int;int isspace int;int isupper int;int iswalnum wint_t;int iswalpha wint_t;int iswblank wint_t;int iswcntrl wint_t;int iswctype wint_t wctype_t;int iswdigit wint_t;int iswgraph wint_t;int iswlower wint_t;int iswprint wint_t;int iswpunct wint_t;int iswspace wint_t;int iswupper wint_t;int iswxdigit wint_t;int isxdigit int;double j0 double;double j1 double;double jn int double;int labs int;double ldexp double int;ldiv_t ldiv int int;lconv* localeconv void;tm* localtime time_t*;tm* localtime64 time64_t*;tm* localtime_r time_t* tm*;tm* localtime64_r time64_t* tm*;double log double;double log10 double;void longjmp jmp_buf int;void* malloc size_t;int mblen char* size_t;int mbrlen char* size_t mbstate_t*;int mbrtowc wchar_t* char* size_t mbstate_t*;int mbsinit mbstate_t*;size_t mbsrtowc wchar_t* char** size_t mbstate_t*;size_t mbstowcs wchar_t* char* size_t;int mbtowc wchar_t* char* size_t;void* memchr void* int size_t;int memcmp void* void* size_t;void* memcpy void* void* size_t;void* memmove void* void* size_t;void* memset void* int size_t;time_t mktime tm*;time64_t mktime64 tm*;double modf double double*;double nextafter double double;double nextafterl double double;double nexttoward double double;double nexttowardl double double;char* nl_langinfo nl_item;void perror char*;double pow double double;int printf char*;int putc int FILE*;int putchar int;int* putenv char*;int puts char*;wint_t putwchar wchar_t FILE*;wint_t putwchar wchar_t;void qsort void* size_t size_t int void*;_Decimal32 quantized32 _Decimal32 _Decimal32;_Decimal64 quantized64 _Decimal64 _Decimal64;_Decimal128 quantized128 _Decimal128 _Decimal128;int quantexpd32 _Decimal32;int quantexpd64 _Decimal64;int quantexpd128 _Decimal128;__bool__ samequantumd32 _Decimal32 _Decimal32;__bool__ samequantumd64 _Decimal64 _Decimal64;__bool__ samequantumd128 _Decimal128 _Decimal128;int raise int;int rand void;int rand_r void;void* realloc void* size_t;int regcomp regex_t* char* int;size_t regerror int regex_t* char* size_t;int regexec regex_t* char* size_t regmatch_t* int;void regfree regex_t*;int remove char*;int rename char* char*;void rewind FILE*;int scanf char*;void setbuf FILE* char*;int setjmp jmp_buf;char* setlocale int char*;int setvbuf FILE* char* int size_t;double sin double;double sinh double;int snprintf char* size_t ...;int sprintf char* char*;double sqrt double;void srand unsigned;int sscanf char* char*;int srtcasecmp char* char*;char* strcat char* char*;char* strchr char* int;int strcmp char* char*;int strcoll char* char*;char* strcpy char* char*;size_t strcspn char* char*;char* strerror int;int strfmon char* size_t char* ...;size_t strftime char* size_t char* tm*;size_t strlen char*;int strncasecmp char* char* size_t;char* strncat char* char* size_t;int strncmp char* char* size_t;char* strncpy char* char* size_t;char* strpbrk char* char*;char* strptime char* char* tm*;char* strrchr char* int;size_t strspn char* char*;char* strstr char* char*;double strtod char* char**;_Decimal32 strtod32 char* char**;_Decimal64 strtod64 char* char**;_Decimal128 strtod128 char* char**;float strtof char* char**;char* strtok char* char*;char* strtok_r char* char* char**;int strtol char* char** int;double strtold char* char**;unsigned int char* char** int;size_t strxfrm char* char* size_t;int swprintf wchar_t* size_t wchar_t*;int swscanf wchar_t* wchar_t*;int system char*;double tan double;double tanh double;time_t time time_t*;time64_t time64 time64_t*;FILE* tmpfile void;char* tmpnam char*;int toascii int;int tolower int;int toupper int;wint_t towctrans wint_t wctrans_t;wint_t towlower wint_t;wint_t towupper wint_t;int ungetc int FILE*;wint_t ungetwc wint_t FILE*;var_type va_arg va_list var_type;void va_copy va_list va_list;void va_end va_list;void va_start va_list variable_name;int vfprintf FILE* char* va_list;int vfscanf FILE* char* va_list;int vfwprintf FILE* wchar_t* va_list;int vfwscanf FILE* wchar_t* va_list;int vprintf char* va_list;int vscanf char* va_list;int vsprintf char* char* va_list;int vsnprintf char* size_t va_list;int vsscanf char* va_list;int vswprintf wchar_t* size_t wchar_t* va_list;int vswscanf wchar_t* wchar_t* va_list;int vwprintf wchar_t* va_list;int vwscanf wchar_t* va_list;int wcrtomb char* wchar_t mbstate_t*;wchar_t* wcscat wchar_t* wchar_t*;wchar_t* wcschr wchar_t* wchar_t;int wcscmp wchar_t* wchar_t*;int wcscoll wchar_t* wchar_t*;wchar_t* wcscpy wchar_t* wchar_t*;size_t wcscspn wchar_t* wchar_t*;size_t wcsftime wchar_t* size_t wchar_t* tm*;size_t wcslen wchar_t*;wcslconv* wcslocaleconv void;wchar_t* wcsncat wchar_t* wchar_t* size_t;int wcsncmp wchar_t* wchar_t* size_t;wchar_t* wcsncpy wchar_t* wchar_t* size_t;wchar_t* wcspbrk wchar_t* wchar_t*;wchar_t* wcsptime wchar_t* wchar_t* tm*;wchar_t* wcsrchr wchar_t* wchar_t;size_t wcsrtombs char* wchar_t** size_t mbstate_t*;size_t wcsspn wchar_t* wchar_t*;wchar_t* wcsstr wchar_t* wchar_t*;double wcstod wchar_t* wchar_t**;_Decimal32 wcstod32 wchar_t* wchar_t**;_Decimal64 wcstod64 wchar_t* wchar_t**;_Decimal128 wcstod128 wchar_t* wchar_t**;float wcstof wchar_t* wchar_t**;wchar_t* wcstok wchar_t* wchar_t* wchar_t**;int wcstol wchar_t* wchar_t** int;double wcstold wchar_t* wchar_t**;size_t wcstombs char* wchar_t* size_t;unsigned int wchar_t* wchar_t** int;size_t wcsxfrm wchar_t* wchar_t* size_t;int wctob wint_t;int wctomb char* wchar_t;wctrans_t wctrans char*;wctype_t wctype char*;int wcswidth wchar_t* size_t;wchar_t* wmemchr wchar_t* wchar_t size_t;int wmemcmp wchar_t* wchar_t* size_t;wchar_t* wmemcpy wchar_t* wchar_t* size_t;wchar_t* wmemmove wchar_t* wchar_t* size_t;wchar_t* wmemset wchar_t* wchar_t size_t;int wprintf wchar_t*;int wscanf wchar_t*;double y0 double;double y1 double;double yn int double;";

  auto index = 0u;
  int begin = 0;

  while (index < text.size()) {
    if (text[index] != ';') {
      index++;
      continue;
    }

    string line = text.substr(begin, index - begin);
    begin = index;
    index++;

    string str = "";
    int cnt = 0;
    FnTy F;
    for (auto i = 0u; i < line.size(); i++) {
      char c = line[i];
      if (isblank(c)) {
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
      if (!FT->getRetTy()->compatWith(*CF.retTy.get())) {
        flag = false;
      }

      if (flag && FT->getArgCnt() != CF.argTy.size()) {
        flag = false;
      }

      if (flag) {
        for (auto j = 0u; j < CF.argTy.size(); j++) {
          if (!FT->getArgTy(j)->compatWith(*CF.argTy[j].get())) {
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

unique_ptr<PType> ClibInfo::fromLiteralTy(string str) {
  if (str == "int") {
    return make_unique<PPlainTy>("i32");
  } else if (str == "char") {
    return make_unique<PPlainTy>("i8");
  } else if (str == "void") {
    return make_unique<PUkTy>();
  } else if (str == "double" || str == "float") {
    return make_unique<PPlainTy>(str);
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