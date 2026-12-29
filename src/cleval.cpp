#include "cllex.hpp"
#include "lua.hpp"
#include "ltable.hpp"
#include <asmjit/core/compiler.h>
#include <asmjit/core/func.h>
#include <asmjit/core/globals.h>
#include <asmjit/core/inst.h>
#include <asmjit/core/operand.h>
#include <asmjit/x86/x86operand.h>
#include "cljit.hpp"
#include <cstddef>
#include <cstdint>
#include <asmjit/core.h>
#include <asmjit/x86.h>
#include <asmjit/host.h>
#include <stdexcept>
#include <sys/ucontext.h>
#include "clobject.hpp"

using namespace asmjit;

static _REGISTER_ *clogReg = nullptr;
int32_t stackRegCounter = 0; // Starts from -40.
RegistersDataGP lua_Registers = RegistersDataGP();
RegistersDataXMM lua_RegistersXMM = RegistersDataXMM();
static bool _xmmUsed = false;

// This calculates with "high precision" about contents in the registers. Eval.

void nothing(x86::Assembler *a, _REGISTER_ *reg) {}
void nothingX(x86::Assembler *a, _XREGISTER_ *reg) {}

enum _LUATYPES_64BITS: uint64_t {
    L_ASM_Func = 0x0006000000000000ULL,
    L_ASM_Numb = 0x0009000000000000ULL,
    L_ASM_Inte = 0x0008000000000000ULL,
    L_ASM_Stri = 0x0004000000000000ULL,
    L_ASM_Obje = 0x0007000000000000ULL,
    L_ASM_Tabl = 0x0005000000000000ULL,
    L_ASM_Nil0 = 0x0001000000000000ULL,
    L_ASM_Bool = 0x0003000000000000ULL,
    L_ASM_Unkn = 0x0002000000000000ULL,
};

enum errCodes: uint8_t {
    notFunction = 0,
};

struct _Warning {
    uint64_t m0;
    uint64_t m2;
    uint64_t m3;
    uint64_t m4;
};
#include <deque>
static std::deque<_Warning> queue;

std::vector<std::vector<LuaLexFrame>> _CPP__insertToFirstPosition(std::vector<LuaLexFrame> toPush, lua_Expression *expr) {
    std::vector<std::vector<LuaLexFrame>> *e = (std::vector<std::vector<LuaLexFrame>>*)expr;
    std::vector<std::vector<LuaLexFrame>> toC;
    toC.push_back(toPush);
    for (std::vector<LuaLexFrame> &VCT: *e) {
        toC.push_back(VCT);
    }
    //toC.insert(toC.cend(), e->begin(), e->end());
    return toC;
}


void _ASM__crash(lua_ErrSignals errCode) {
    m_LuaErrorHandler->reportError(errCode, 0, "During execution: Not a function.");
}

void _ASM_DEBUGGER_STOP() {
    //a->mov(x86::rax, 34);
    //a->syscall();
}

void _ASM__movToReg(x86::Gp cR, x86::Gp b) {
    if (cR == b)
        return;
    a->mov(cR, b);
}

void _ASM__insertNull(x86::Gp toGp) {
    a->xor_(toGp, toGp);
}

uint64_t _ASMH__makeCoolTypeCMPROR(LuaType type) {
    // Pass a strong and cool uinteger just to compare with the TAG_MASK
    uint64_t base = 0x7FF0000000000000ULL | type << 48;
    return base;
}

Values __ASM_F_STRINGMANIPULATOR_CONCAT2(TString *a, TString *b) {
    a = (TString*)((uintptr_t)a & PTR_MASK);
    b = (TString*)((uintptr_t)b & PTR_MASK);
    char *res = new char[a->len+b->len];
    uint32_t final_res_len;
    memcpy(res, a->data, a->len); // a->len == std::string(a).size()
    final_res_len = a->len;
    memcpy(&res[final_res_len], b->data, b->len);
    final_res_len += b->len;
    TString *OBJ = new TString();
    OBJ->IDX = stringTable.size()+1;
    OBJ->data = res;
    OBJ->len = final_res_len;
    stringTable[std::string(OBJ->data)] = *OBJ;
    return lua_makeVar(OBJ, LuaString); //More portable usage.
}

void _ASM__concat(x86::Gp ret, x86::Gp string0, x86::Gp string1) {
    auto sign = FuncSignature::build<uint64_t, uint64_t, uint64_t>();
    InvokeNode *concat;
    a->invoke(Out(concat), (uint64_t)__ASM_F_STRINGMANIPULATOR_CONCAT2, sign);
    concat->set_arg(0, string0);
    concat->set_arg(1, string1);
    concat->set_ret(0, ret);
}

x86::Gp _ASM__cmpVarType(x86::Gp base, LuaType toType) {
    uint64_t tCMP = _ASMH__makeCoolTypeCMPROR(toType);
    uint64_t tCMP_ = 0xFFFF000000000000ULL;
    x86::Gp _t0 = a->new_gp64();
    x86::Gp _t1 = a->new_gp64();
    a->mov(_t0, base);
    a->mov(_t1, (uint64_t)tCMP_);
    a->and_(_t0, _t1);
    a->mov(_t1, (uint64_t)tCMP);
    a->cmp(_t0, _t1);
    return base;
}

void _ASM__getFromTableIndex(uint8_t mode, x86::Gp regNameTable, uint64_t baseTable1, x86::Gp regCounter, uint32_t regCounter0, x86::Gp regNameRet, bool getPtr = false) {
    if (mode == 1) { // Registers based
        Label _of = a->new_label();
        Label _end = a->new_label();
        x86::Gp _toUse0 = a->new_gp64();
        x86::Gp _toUse1 = a->new_gp64();
        x86::Gp _toUse2 = a->new_gp64();
        a->dec(regCounter);
        a->mov(_toUse0, x86::qword_ptr(regNameTable, offsetof(lua_Table, used_on_amap)));
        a->cmp(regCounter, _toUse0);
        a->jae(_of);
        a->mov(_toUse0, x86::qword_ptr(regNameTable, offsetof(lua_Table, array)));
        a->shl(regCounter, 3);
        if (!getPtr)
            a->mov(regNameRet, x86::qword_ptr(_toUse0, regCounter));
        else
            a->lea(regNameRet, x86::qword_ptr(_toUse0, regCounter));
        a->jmp(_end);
        a->bind(_of);
        a->xor_(regNameRet, regNameRet);
        a->bind(_end);
    } else {
        Label _of = a->new_label();
        Label _end = a->new_label();
        x86::Gp _table = a->new_gp64();
        x86::Gp _counter = a->new_gp64();
        x86::Gp _scrath = a->new_gp64();
        a->movabs(_table, baseTable1); //r10
        a->mov(_counter, regCounter0); //r8
        a->mov(_scrath, x86::qword_ptr(_table, offsetof(lua_Table, used_on_amap))); //r11,r10
        a->cmp(_counter, _scrath); // Inserted as an imm32 r8,r11
        a->jae(_of);
        a->mov(_scrath, x86::qword_ptr(regNameTable, offsetof(lua_Table, array)));//r11,S(regNameTable)
        a->mov(_table, regCounter0*8);//r10
        if (!getPtr)
            a->mov(regNameRet, x86::qword_ptr(_scrath, _table)); //r11,r10
        else
            a->lea(regNameRet, x86::qword_ptr(_scrath, _table)); //"
        a->jmp(_end);
        a->bind(_of);
        a->xor_(regNameRet, regNameRet);
        a->bind(_end);
    }
    // a->ud2();
}

static Node *alloc_node() {
    return new Node();
}

// PRC0
void _ASM__booleanProc(x86::Gp p0, x86::Gp p1, _Lua_Lex_Keys op) {
    
}

// MATH PROCCESORS
void _ASM__vectorialProc(x86::Vec p0, x86::Vec p1, _Lua_Lex_Keys op) {
    switch (op) {
        case _L_SYNTAX_DEC: {
            a->subsd(p0, p1);
            break;
        }
        case _L_SYNTAX_SUM: {
            a->addsd(p0, p1);
            break;
        }
        case _L_SYNTAX_DIV: {
            a->divsd(p0, p1);
            break;
        }
        case _L_SYNTAX_MUL: {
            a->mulsd(p0, p1);
            break;
        }
        default: {
            m_LuaErrorHandler->reportError(_lua_es_NonFunction, 0, std::string("Unknown key: " + std::to_string(static_cast<int>(op))));
            break;
        }
    }
}
void _ASM__GPR_Proc(x86::Gp p0, x86::Gp p1, _Lua_Lex_Keys op) {
    switch (op) {
        case _L_SYNTAX_DEC: {
            a->sub(p0, p1);
            break;
        }
        case _L_SYNTAX_SUM: {
            a->add(p0, p1);
            break;
        }
        case _L_SYNTAX_DIV: {
            x86::Gp rem = a->new_gp64();
            a->cdq(rem, p0);
            a->div(rem, p0, p1);
            break;
        }
        case _L_SYNTAX_MUL: {
            a->imul(p0, p1);
            break;
        }
        default: {
            m_LuaErrorHandler->reportError(_lua_es_NonFunction, 0, std::string("Unknown key: " + std::to_string(static_cast<int>(op))));
            break;
        }
    }
}

static char* drt(uint8_t s, const char *t1, TString *k) {
    std::string h1 = std::string(k->data, k->len);
    char *map = (char*)malloc(s + k->len);
    memcpy(map, t1, s);
    memcpy(&map[s], k->data, k->len);
    return map;
}

void _ASMH__rs_searchInTable(x86::Gp X, std::pair<bool, std::pair<x86::Gp, TString*>> key, x86::Gp toGp, bool pointer) {
    // Labels
    Label _notFound = a->new_label();
    Label _found = a->new_label();
    Label __loop = a->new_label();
    Label __END__ = a->new_label();
    Label _endLine = a->new_label();
    x86::Gp slotNodes = a->new_gp64(); // ?RSI__SIT
    x86::Gp keyContainer0 = a->new_gp64(); // kContainer__SIT
    x86::Gp keyContainer1 = a->new_gp64(); // key__SIT
    x86::Gp tstring = a->new_gp64(); // idk
    x86::Gp rawKey;
    if (key.first)
        a->mov(keyContainer0, x86::qword_ptr(key.second.first));
    else
        a->mov(keyContainer0, key.second.second->IDX);
    if (!pointer) {
        a->mov(keyContainer1, keyContainer0);
    } else {
        rawKey = a->new_gp64();
        a->mov(rawKey, (uint64_t)key.second.second);
        a->mov(keyContainer1, x86::qword_ptr(rawKey));
    }
    
    a->and_(keyContainer0, x86::qword_ptr(X, offsetof(lua_Table, hmask)));
    a->shl(keyContainer0, 5);
    a->mov(slotNodes, x86::qword_ptr(X, offsetof(lua_Table, nodes)));
    
    a->bind(__loop);
    a->mov(tstring, x86::qword_ptr(slotNodes, keyContainer0)); // void *tstring = (void*)&slotNodes[keyContainer0 + offsetof(TString, IDX)];
    a->test(tstring, tstring);
    a->jz(_notFound);
    a->cmp(keyContainer1, x86::qword_ptr(tstring));
    a->je(_found);
    a->add(keyContainer0, offsetof(Node, next));
    a->mov(keyContainer0, x86::qword_ptr(slotNodes, keyContainer0));
    a->test(keyContainer0, keyContainer0);
    a->jz(_notFound);
    a->xor_(keyContainer0, keyContainer0);
    a->jmp(__loop);
    a->bind(_notFound);
    if (pointer) {
        auto sign = FuncSignature::build<uint64_t, uint64_t, uint64_t, uint64_t>();
        x86::Gp rdi = a->new_gp64();
        x86::Gp rsi = a->new_gp64();
        x86::Gp rdx = a->new_gp64();
        a->mov(rdi, X);
        a->mov(rsi, rawKey);
        a->xor_(rdx, rdx);
        InvokeNode *setValueFunc;
        a->invoke(Out(setValueFunc), (uint64_t)_F_ASM_NOTGUARANTEED_SETVALUE, sign);
        setValueFunc->set_arg(0, rdi);
        setValueFunc->set_arg(1, rsi);
        setValueFunc->set_arg(2, rdx);
        setValueFunc->set_ret(0, toGp);
        a->jmp(__END__);
    } else {
        a->xor_(toGp, toGp);
        a->jmp(__END__);
    }
    a->bind(_found);
    a->add(keyContainer0, offsetof(Node, val));
    a->emit(pointer ? x86::Inst::kIdLea : x86::Inst::kIdMov, toGp, x86::qword_ptr(slotNodes, keyContainer0));
    a->bind(__END__);
}

void _ASM__getContentsFromMGENERAL(TString *key, x86::Gp toGp, bool modify = false) {;
    x86::Gp tblPtr = a->new_gp64();
    a->mov(tblPtr, (uint64_t)m_General);
    _ASMH__rs_searchInTable(tblPtr, std::pair<bool, std::pair<x86::Gp, TString*>>(false, std::pair<x86::Gp, TString*>(x86::noReg, key)), toGp, modify);
}

/*
 * Modifying value reference.
 * 0 = No modifications required
 * 1 = Stands for own register modifications, no need to recall [Likely integers and numbers]
 * 2 = Needed direct pointer access
 */

std::pair<x86::Gp, x86::Mem> *_getActiveVariableInfo(TString *sym, lua_Scope *rScope, lua_localSymbol **symT, bool &ooos) {
    lua_Scope *scope = rScope;
    std::string symSTR = std::string(sym->data, sym->len);
    SymbolTable *symTable = &scope->symbols;
    _CNT_:
    if (symTable)
        for (auto &i: *symTable) {
            if (i.second.id == symSTR) {
                *symT = &i.second;
                return &i.second.located;
            }
        }
    else
        return new std::pair<x86::Gp, x86::Mem>({x86::Gp(x86::cx), x86::Mem()});
    symTable = scope->rSCOPE ? &scope->rSCOPE->symbols : nullptr;
    scope = scope->rSCOPE;
	ooos = true;
    goto _CNT_;
}

// first=Register, second=High performance local register used
std::pair<Operand, bool> _ASM__searchSymbolToUse(x86::Gp toGp, TString *sym, lua_Scope *actScope, uint32_t toModify) {
    //NOTE: Maybe replace x86::Gp with a asmjit::Operand argument for memory addresses
    std::string symSTR = std::string(sym->data, sym->len);
    lua_localSymbol *symT;
	bool outOfOriginalScope = false;
    auto *HSV = _getActiveVariableInfo(sym, actScope, &symT, outOfOriginalScope);
    if (HSV->first == x86::cx) { //TODO: Search for another!
        delete HSV;
        _ASM__getContentsFromMGENERAL(sym, toGp, toModify);
        Operand toRet = toGp;
        if (toModify) {
            x86::Mem x;
            x.set_base(toGp);
            toRet = x;
        }
        return {toRet, true};
    } else {
        // Are HSV...
        // Impossible anyways if that are out of our range.
        // toModify bool will be ignored in this case.
        Operand x;
		if (HSV->first == x86::noReg) {
			if (!HSV->second.has_base()) {
				x = Imm(0);
				goto finishedLine;
			}
			if (!outOfOriginalScope) {
				x86::Gp hsv_target = a->new_gp64();
				a->emit(x86::Inst::kIdMov, hsv_target, HSV->second);
				HSV->first = hsv_target;
				x = hsv_target;
				if (actScope->saveVars.find(symSTR) == actScope->saveVars.end() && actScope->saveVarsACT)
					actScope->saveVars.emplace(symSTR);
				
			} else {
				x = HSV->second;
			}
		} else {
			x = HSV->first;
		}
		finishedLine:
        if (symT->cacheReg == UINT8_MAX)
            return {x, true}; // emit untag
        return {x, false};
    }
}

void _ASM__doCrash(uint64_t x) {
    x86::Gp iRet = a->new_gp64();
    a->xor_(iRet, iRet);
    a->mov(iRet, x);
    a->ud2();
    /*auto sign = FuncSignature::build<void, uint64_t>();
    x86::Gp arg0 = a->new_gp64();
    a->mov(arg0, (uint64_t)x);
    InvokeNode *crh;
    a->invoke(Out(crh), (uint64_t)_ASM__crash, sign);
    crh->set_arg(0, arg0);*/
}

bool _CPP__existsMoreOnWay(std::vector<LuaLexFrame> *vct, uint32_t pos) {
    try {
        if (vct->at(pos+1).key == _L_OVERALLTYPECHECKER) {
            return false;
        } else {
            return true;
        }
    } catch (std::out_of_range &e) {
        return false;
    }
    return true;
}

x86::Gp _ASM__runOpCode__checkArithmeticRegister__tInteger(x86::Gp reg) {
    Label _B_isInteger = a->new_label();
    Label _B_crashZone = a->new_label();
    _ASM__cmpVarType(reg, LuaInteger);
    a->je(_B_isInteger);
    _ASM__cmpVarType(reg, LuaNumber);
    a->jne(_B_crashZone);
    x86::Vec NN = a->new_vec128();
    a->movq(NN, reg);
    a->cvttsd2si(reg, NN);
    a->jmp(_B_isInteger);
    a->bind(_B_crashZone);
    _ASM__doCrash(_lua_es_InvalidType);
    a->bind(_B_isInteger);
    return reg;
}

void _ASM__unmaskReg(x86::Gp x) {
    a->shl(x, 16);
    a->shr(x, 16);
}

Reg _ASM__runOpCode(uint64_t rawOpcode, Reg op0r, Reg op1r, bool check0 = true, bool check1 = true) {
    // for now, no.
    check0 = false;
    check1 = false;
    // Opcode should had info about which subtype should it be...
    uint64_t opcode = rawOpcode & 0x00000000000000FFULL;
    uint64_t mode = (rawOpcode >> 4) & 0x00000000000000FFULL;
    int oQ = static_cast<int>(opcode);
    // Math.
    if (oQ > 39 && oQ < 46) {
        if (op0r.is_vec128() || op1r.is_vec128()) {
            // Maybe vectors would work.
            x86::Vec x0;
            x86::Vec x1;
            if (op0r.is_gp64()) {
                // Transform.
                x0 = a->new_vec128();
                x86::Gp op0 = x86::Gp::make_r64(op0r.id());
                if (check1) {
                    Label _isNumber = a->new_label();
                    Label _iCrash = a->new_label();
                    _ASM__cmpVarType(op0, LuaNumber);
                    a->je(_isNumber);
                    // If not, transform it.
                    _ASM__cmpVarType(op0, LuaInteger);
                    a->jne(_iCrash);
                    _ASM__unmaskReg(op0);
                    a->cvtsi2sd(x0, op0);
                    a->jmp(_isNumber);
                    a->bind(_iCrash);
                    _ASM__doCrash(_lua_es_InvalidType);
                    a->bind(_isNumber);
                } else {
                    a->movq(x0, op0);
                }
            } else {
                x0 = x86::Vec::make_v128(op0r.id());
            }
            if (op1r.is_gp64()) {
                x1 = a->new_vec128();
                x86::Gp op1 = x86::Gp::make_r64(op1r.id());
                if (check1) {
                    Label _isNumber = a->new_label();
                    Label _iCrash = a->new_label();
                    _ASM__cmpVarType(op1, LuaNumber);
                    a->je(_isNumber);
                    // If not, transform it.
                    _ASM__cmpVarType(op1, LuaInteger);
                    a->jne(_iCrash);
                    _ASM__unmaskReg(op1);
                    a->cvtsi2sd(x1, op1);
                    a->jmp(_isNumber);
                    a->bind(_iCrash);
                    _ASM__doCrash(_lua_es_InvalidType);
                    a->bind(_isNumber);
                } else {
                    a->movq(x1, op1);
                }
            } else {
                x1 = x86::Vec::make_v128(op1r.id());
            }
            _ASM__vectorialProc(x0, x1, static_cast<_Lua_Lex_Keys>(opcode));
            return x0;
        } else {
            x86::Gp op0 = x86::Gp::make_r64(op0r.id());
            x86::Gp op1 = x86::Gp::make_r64(op1r.id());
            if (check0)
                _ASM__runOpCode__checkArithmeticRegister__tInteger(op0);
            if (check1)
                _ASM__runOpCode__checkArithmeticRegister__tInteger(op1);
            _ASM__GPR_Proc(op0, op1, static_cast<_Lua_Lex_Keys>(opcode));
        }
        return op0r;
    } else if (oQ == 15 || oQ == 21 || oQ == 12) {
        x86::Gp op0 = x86::Gp::make_r64(op0r.id());
        x86::Gp op1 = x86::Gp::make_r64(op1r.id());
        switch (opcode) {
            case _L_OR: {
                //a->or_(op0, op0, op1); // Returns corrupted data when both has data.
                Label _jmpIfNZero = a->new_label();
                a->test(op0, op0);
                a->jnz(_jmpIfNZero);
                a->mov(op0, op1);
                a->bind(_jmpIfNZero);
                return op0;
            }
			case _L_AND: {
				Label _jmpIfNZero = a->new_label();
				Label _final = a->new_label();
				a->test(op0, op0);
				a->jnz(_jmpIfNZero);
				// a->xor_(op0, op0);
				a->jmp(_final);
				a->bind(_jmpIfNZero);
				a->mov(op0, op1);
				a->bind(_final);
				return op0;
			}
            case _L_NOT: {
                /// !!! NOT USED!
                return op0;
            }
            default: {}
        }
    } else if (oQ > 28 && oQ < 34) { // STR/BOOL
        x86::Gp op0 = x86::Gp::make_r64(op0r.id());
        x86::Gp op1 = x86::Gp::make_r64(op1r.id());
        x86::Gp scratch0 = a->new_gp64();
        switch (opcode) {
            // Boolean cases.
            case _L_EQUALS: {
                a->cmp(op0, op1);
                a->setz(op0);
                return op0;
            }
            case _L_EQUALS_OR_MORE: {
                a->cmp(op0, op1);
                a->setc(op0);
                return op0;
            }
            case _L_EQUALS_OR_MINUS: {
                a->xor_(scratch0, scratch0);
                a->cmp(op0, op1);
                a->setc(scratch0);
                a->setz(op0);
                a->or_(op0, scratch0);
                return op0;
            }
            case _L_DOESNT_EQUALS: {
                a->cmp(op0, op1);
                a->setz(op0);
                a->not_(op0);
                return op0;
            }
            // String cases
            case _L_CONCAT: {
                _ASM__concat(op0, op0, op1);
                return x86::Gp::make_r64(op0r.id());
            }
            default: {
                m_LuaErrorHandler->reportError(_lua_es_BadSyntax, 0, "Unknown resources.");
                _ASM__insertNull(op0);
                break;
            }
        }
    }
    return x86::Gp::make_r64(op0r.id());
}

void _ASM__constructArgsCall(std::vector<std::vector<LuaLexFrame>> *expr, std::vector<x86::Gp> *gps, lua_Scope *scope) {
    uint64_t argCounter = 0;
    x86::Mem argStack;
    x86::Gp argPtr;
    if (expr->size() > 0) {
        if (expr->size() > 2) {
            argStack = a->new_stack((expr->size() - 2)*8, 8);
            argPtr = a->new_gp_ptr();
        }
        for (std::vector<LuaLexFrame> &arg: *expr) {
            if (argCounter < 2) {
                if (arg.size() == 0)
                    continue;
                if (arg.at(0).key == _L_OVERALLTYPECHECKER) {
                    // Should be ignored as well.
                    continue;
                } else {
                    x86::Gp res = a->new_gp64();
                    asmjit::Operand resForArg = CLUA_EvalExprNReturn(&arg, scope, {false, res}, false, false);
                    if (resForArg.is_vec128())
                        a->movq(res, x86::Vec::make_v128(resForArg.id()));
                    else {
                        if (res.is_gp64()) {
                            res = resForArg.as<x86::Gp>();
                        } else {
                            a->emit(x86::Inst::kIdMov, res, resForArg);
                        }
                    }
                    //node->set_arg(argCounter, res);
                    gps->push_back(res);
                }
            } else {
                // Load it into memory
                x86::Gp res = a->new_gp64();
                asmjit::Operand resForArg = CLUA_EvalExprNReturn(&arg, scope, {true, res}, false, false);
                if (resForArg.is_vec128())
                    a->movq(res, x86::Vec::make_v128(resForArg.id()));
                else {
                    if (res.is_gp64()) {
                        res = resForArg.as<x86::Gp>();
                    } else {
                        a->emit(x86::Inst::kIdMov, res, resForArg);
                    }
                }
                x86::Mem argIdx(argStack);
                argIdx.set_index(argPtr);
                argIdx.set_size(8);
                a->mov(argIdx, res);
                a->inc(argPtr);
            }
            argCounter++;
        }
        if (expr->size() > 2) {
            // Set third array..
            x86::Gp argArray = a->new_gp_ptr();
            a->lea(argArray, argStack);
            gps->push_back(argArray);
            //node->set_arg(2, argArray);
        }
    }
}

void _ASM__bindArguments(std::vector<x86::Gp> gprs, InvokeNode *node) {
    uint64_t i = 0;
    x86::Gp gp;
    while (true) {
        try {
            gp = gprs.at(i);
        } catch (std::out_of_range &e) {
            break;
        }
        node->set_arg(i, gp);
        i++;
    }
}



std::pair<bool, uint8_t> _CPP__emittedAnyOpcode(_Lua_Lex_Keys c) {
    int oQ = static_cast<int>(c);
    if (oQ > 39 && oQ < 46) {
        return {true, 1}; // Math operators.
    }
    if (oQ > 28 && oQ < 34) {
        return {true, 2}; // String/Booleans operators.
    }
    if (oQ == 12) {
		return {true, 2}; // _L_AND : Boolean
	}
    if (oQ == 15) {
        return {true, 3};
    }
    return {false, 0};
}

bool _areThereNextValuesToGet(std::vector<LuaLexFrame> *vct, uint64_t pos) {
    try {
        LuaLexFrame &thing = vct->at(pos+1);
        if (thing.key != _L_ON_TO_GO_END && thing.key != _L_OVERALLTYPECHECKER)
            return true;
        else
            return false;
    } catch (std::out_of_range &e) {
        return false;
    }
}

asmjit::Operand _ASM__getPathToSelGp(std::vector<LuaLexFrame> *vct, x86::Gp RN, lua_Scope *aSCP, bool pointer, bool preservRegister, bool shutCheck) {
    //TODO: Replace x86::Gp to asmjit::Operand for memory address support
    bool gotFirst = false;
    bool continuity = false;
    LuaLexFrame *actual = nullptr;
    uint64_t pos = 0;    
    uint64_t superMode = 0; // How we should interpret the value for expr brkt
    x86::Gp toRet = RN;
    while (true) {
        try {
            actual = &vct->at(pos);
        } catch (std::out_of_range &e) {
            /*if (pointer) {
                x86::Mem mem;
                mem.set_base(toRet);
                mem.set_offset(0);
                return mem;
            }*/ // Should go to somewhere else, not here.
            return toRet;
        }
        switch (actual->key) {
            case _L_VARNAME: {
                if (!gotFirst) {
                    std::pair<Operand, bool> res = _ASM__searchSymbolToUse(RN, (TString*)actual->a, aSCP, pointer && !_areThereNextValuesToGet(vct, pos));
                    if (res.first.is_mem())
                        if (_areThereNextValuesToGet(vct, pos)) {
                            a->emit(pointer ? x86::Inst::kIdLea : x86::Inst::kIdMov, toRet, res.first);
                        } else
                            return res.first;
                    else
                        toRet = res.first.as<x86::Gp>();
                    gotFirst = true;
                } else {
                    if (!continuity) {
                        m_LuaErrorHandler->reportError(_lua_es_BadSyntax, (uint64_t)actual->debugSymbolLine, "Expected '.' to continue table searching but found nothing.");
                        _ASM__insertNull(toRet);
                        goto _RET;
                    } else {
                        _ASMH__rs_searchInTable(toRet, std::pair<bool, std::pair<x86::Gp, TString*>>(false, std::pair<x86::Gp, TString*>(x86::noReg, (TString*)actual->a)), RN, pointer && !_areThereNextValuesToGet(vct, pos));
						toRet = RN;
                    }
                } 
                break;
            }
            case _L_ON_TO_GO: {
                if (actual->ATTRIB == 0) { // non brkt
                    continuity = true;
                } else if (actual->ATTRIB == 0xFF) {
                    // Object calling.
                    continuity = true;
                }
                // if (continuity) {
					// Set toRet ready for index
					if (pos >= 1) {
						TString *pathSide;
						lua_localSymbol *CCT = nullptr;
						bool notused;
						std::pair<x86::Gp, x86::Mem> *avi;
						LuaLexFrame *frameB = nullptr;
						try {
							frameB = &vct->at(pos - 1);
						} catch (std::out_of_range &e) {
							m_LuaErrorHandler->reportError(_lua_es_BadSyntax, 0, "Unexpected reading!");
							_ASM__insertNull(RN);
							goto shouldNOTunmask;
						}
						// Classify it
						if (frameB->key == _L_EXPRESSION_BRKT) {
							goto shouldUnmask;
						} else if (frameB->key == _L_VARNAME) {
							pathSide = (TString*)frameB->a;
						} else if (frameB->key == _L_ON_TO_GO) {
							// What the actual hell?
							_ASM__insertNull(RN);
							goto shouldUnmask;
						}
						
						if (pos < 2) {
							avi = _getActiveVariableInfo(pathSide, aSCP, &CCT, notused);
							if (CCT && CCT->qID != 3) {
								if (CCT->cacheReg != UINT8_MAX) {
									goto shouldNOTunmask;
								} else {
									CCT->cacheReg = 0;
									CCT->located.first = toRet;
								}
							} else {
								// delete CCT;
							}
						}
						shouldUnmask:
						_ASM__unmaskReg(toRet);
						shouldNOTunmask:
						__asm__("nop");
					}
				// }
                break;
            }
            case _L_EXPRESSION_BRKT: {
                x86::Gp res_ = a->new_gp64();
                x86::Gp res;
                Operand resRaw = CLUA_EvalExprNReturn(&actual->EXPR_BRKT, aSCP, std::pair<bool, x86::Gp>(true, res_), pointer && !_areThereNextValuesToGet(vct, pos));
                _Lua_Lex_Keys superMode = actual->EXPR_BRKT.at(0).key;
                x86::Vec num;
                Operand wrapper;
                if (resRaw.is_vec128()) {
                    if (superMode == _L_DOUBLE)
                        goto _CNT0;
                    else {
                        // Err!
                    }
                } else if (resRaw.is_gp64()) {
                    res = resRaw.as<x86::Gp>();
                } else if (resRaw.is_imm()){
                    res = res_;
                    asmjit::Imm x = resRaw.as<Imm>().value() & PTR_MASK; // At any case, delete the mask
                    a->mov(res, x);
                    goto l_intNoUnmask;
                } else if (resRaw.is_mem()) {
                    res = res_;
                    a->mov(res, resRaw.as<x86::Mem>());
                }
                switch (superMode) {
                    case _L_DOUBLE: {
                        wrapper = resRaw;
                        if (!resRaw.is_vec128()) {
                            wrapper = a->new_vec128();
                            a->emit(x86::Inst::kIdMovq, wrapper, resRaw);
                        }
                        _CNT0:
                        a->cvttsd2si(res, wrapper.as<x86::Vec>());
                        goto l_intNoUnmask;
                    }
                    case _L_INT: {
                        if (res_ == res)
                            _ASM__unmaskReg(res);
                        else {
                            // Needed to make a new register or it will modify the original value for 'variable'
                            a->mov(res_, res);
                            res = res_;
                        }
                        l_intNoUnmask:
                        if (superMode == _L_STRING2)
							goto string2_ref;
                        _ASM__getFromTableIndex(1, toRet, 0, res, 0, RN, pointer && !_areThereNextValuesToGet(vct, pos));
						toRet = RN;
                        break;
                    }
                    case _L_STRING2: {
						string2_ref:
                        _ASM__unmaskReg(res);
                        _ASMH__rs_searchInTable(toRet, std::pair<bool, std::pair<x86::Gp, TString*>>(true, std::pair<x86::Gp, TString*>(res, nullptr)), RN, pointer && !_areThereNextValuesToGet(vct, pos));
						toRet = RN;
                        break;
                    }
                    default: {
                        _ASM__doCrash(_lua_es_InvalidType);
                    }
                }
                break;
            }
            default: {
                //what
            }
        }
        pos++;
    }
    _RET:
    return toRet;
}

bool _CPP__shouldCheckVarType(LuaType nowType, LuaType toProc) {
    if (nowType == toProc && nowType != LuaUnknown && toProc != LuaUnknown)
        return false;
    return true;
}

bool _CPP__specialKey(_Lua_Lex_Keys k) {
    switch (k) {
        case _L_OVERALLTYPECHECKER:
        case _L_NEWLINE: return true;
        default: return false;
    }
}

std::pair<bool, uint8_t> _CPP__areThereOpInstruction(std::vector<LuaLexFrame> *l, uint32_t pos) {
    try {
        LuaLexFrame qID = l->at(pos);
        return {!_CPP__specialKey(qID.key), _CPP__emittedAnyOpcode(qID.key).second};
    } catch (std::out_of_range &e) {
        return {false, 0};
    }
}

uint64_t cCounter0 = 0;

x86::Gp _ASMH__allocNewRegIfNeeded(x86::Gp *reg) {
    if (*reg == x86::noReg)
        *reg = a->new_gp64();
    return *reg;
}

// CLUA's main function for eval. Returns true with a string when it are saved to normal GPs but in r12..15 registers, returns false with that
asmjit::Operand CLUA_EvalExprNReturn(std::vector<LuaLexFrame> *k, lua_Scope *scope, std::pair<bool, x86::Gp> saveSpecificallyTo, bool getPointerInsteadofRawD, bool noTag, std::pair<uint32_t*, _Lua_Lex_Keys> middleCheck) {
    LuaLexFrame *PTR = nullptr;
    uint32_t pos = (middleCheck.first != nullptr) ? *middleCheck.first : 0;
    LuaLexFrame objectName;
    _Lua_Lex_Keys op = _L_NONE;
    x86::Gp toRet = saveSpecificallyTo.first ? saveSpecificallyTo.second : x86::noReg;
    asmjit::Operand dataContainer;
    std::pair<bool, asmjit::Reg> specialValue{false,x86::noReg};
    uint64_t luatype = 0;
    uint64_t scratch0 = 0x0ULL;
    std::pair<bool, uint8_t> opcodeStatus;
    bool opcode__NOT = false; // _L_NOT
    LuaType latestOpType = LuaUnknown;
    bool lastOperandIsLocal = false;
	bool notOperand = false;
	if (k->size() > 0) {
		LuaLexFrame frame0 = k->at(0);
		if (frame0.key == _L_NOT) {
			notOperand = true;
		}
	}
    while (true) {
        try {
            PTR = &k->at(pos);
        } catch (std::out_of_range &e) {
            if (specialValue.first) {
                // Yet not cleaned, but anyways returning this..
                if (saveSpecificallyTo.first) {
                    // Or convert..
                    a->movq(saveSpecificallyTo.second, x86::Vec::make_v128(specialValue.second.id()));
					if (notOperand) {
						x86::Gp UT = a->new_gp64();
						a->xor_(UT, UT);
						a->test(saveSpecificallyTo.second, saveSpecificallyTo.second);
						a->cmovnz(saveSpecificallyTo.second, UT);
						a->cmovz(saveSpecificallyTo.second, x86::rsp);
					}
                    return saveSpecificallyTo.second;
                } else {
                    return specialValue.second;
                }
            } else {
                if (saveSpecificallyTo.first && !dataContainer.is_none()) {
                    a->emit(x86::Inst::kIdMov, saveSpecificallyTo.second, dataContainer);
                    dataContainer = Operand();
					if (notOperand) {
						x86::Gp UT = a->new_gp64();
						a->xor_(UT, UT);
						a->test(saveSpecificallyTo.second, saveSpecificallyTo.second);
						a->cmovnz(saveSpecificallyTo.second, UT);
						a->cmovz(saveSpecificallyTo.second, x86::rsp);
					}
                    return saveSpecificallyTo.second;
                } else if (saveSpecificallyTo.first && saveSpecificallyTo.second != toRet) { // Concat may modify this value..
                    a->mov(saveSpecificallyTo.second, toRet);
                }
                if (notOperand) {
					x86::Gp UT = a->new_gp64();
					a->xor_(UT, UT);
					a->test(toRet, toRet);
					a->cmovnz(toRet, UT);
					a->cmovz(toRet, x86::rsp); // Not a viable way but it is good.
				}
                return dataContainer.is_none() ? toRet : dataContainer;
            }
        }
        _Lua_Lex_Keys opcode = PTR->key;
        opcodeStatus = _CPP__emittedAnyOpcode(opcode);
        if (opcodeStatus.first) {
            op = static_cast<_Lua_Lex_Keys>(scratch0 | opcode); // merge both for better optimization (if it exists)
        }
        switch (opcode) {
            // Some special keys
            case _L_DOUBLE: luatype = LuaNumber; goto _specialKeysNow;
            case _L_INT: luatype = LuaInteger; goto _specialKeysNow;
            case _L_STRING2: {
                luatype = LuaString;
                _specialKeysNow:
                scratch0 = luatype << 4;
                break;
            }
            case _L_OBJECTCODENAME: {
                objectName = *PTR;
                break;
            }
            case _L_EXPRESSION: {
                asmjit::Operand res = CLUA_EvalExprNReturn(&PTR->EXPR.at(0), scope, {op == _L_NONE, op != _L_NONE ? toRet : _ASMH__allocNewRegIfNeeded(&toRet)}, getPointerInsteadofRawD && _CPP__areThereOpInstruction(k, pos+1).first, _CPP__areThereOpInstruction(k, pos+1).first);
                if (op != _L_NONE) {
                    // Prefer specialValue rather than toRet... If specialValue aren't empty
                    asmjit::Reg resNow = _ASM__runOpCode(op, specialValue.first ? specialValue.second : toRet, res.as<Reg>());
                    if ( _CPP__areThereOpInstruction(k, pos+1).first) {
                        // Save this
                        if (resNow.is_vec128()) {
                            specialValue = {true, resNow};
                        } else {
                            specialValue = {false, x86::noReg};
                        }
                    } else {
                        // Merge resNow if it are a vector
                        if (saveSpecificallyTo.first) {
                            // Should be saved "forced" to a GP
                            a->movq(toRet, x86::Vec::make_v128(resNow.id())); // Obviously tagged
                        } else {
                            // Can return resNow safely
                            specialValue = {true, resNow};
                        }
                    }
                    op = _L_NONE;
                } else {
                    // Should check if res are a vec..
                    if (res.is_vec128()) {
                        specialValue = {true, res.as<Reg>()};
                    } else if (res.is_imm()) {
                        if (!_CPP__areThereOpInstruction(k, pos+1).first) {
                            dataContainer = res;
                            specialValue = {false, x86::noReg};
                        } else {
                            a->mov(_ASMH__allocNewRegIfNeeded(&toRet), res.as<Imm>());
                        }
                    } else if (res.is_gp64()) {
                        toRet = res.as<x86::Gp>();
                    }
                }
                break;
            }
            case _L_TABLE: {
                // Values shouldn't exist well..
                if (specialValue.first) {
                    m_LuaErrorHandler->reportError(_lua_es_InvalidUsage, 0, "Vec128[double precision value] can't be converted into a General Purpose Reg. [table]");
                    m_LuaErrorHandler->setFatal(true);
                    _ASM__doCrash(_lua_es_FutureCrashAtRuntime);
                    return x86::noReg;
                }
                ///
                std::pair<bool, lua_Table*> builtTable = _LTABLE_HELPER__buildTable(&PTR->EXPR_BRKT, (uint64_t)scope);
                if (builtTable.first) {
                    Values varData = noTag ? (uint64_t)builtTable.second : lua_makeVar(builtTable.second, LuaTable);
                    a->mov(_ASMH__allocNewRegIfNeeded(&toRet), varData);
                } else {
                    // Not built at compile time, so it might be built in runtime time.
                    x86::Gp table = lua_genTable__Online(&PTR->EXPR_BRKT, scope, PTR->ATTRIB, nullptr);
                    a->mov(_ASMH__allocNewRegIfNeeded(&toRet), table); // tablos controla mi mente !!!
                    if (noTag) {
                        _ASM__unmaskReg(_ASMH__allocNewRegIfNeeded(&toRet));
                    }
                }
                break;
            }
            case _L_NOT: {
                opcode__NOT = !opcode__NOT;
                break;
            }
            case _L_CALL: {
                //_ASM__constructArgsCall
                auto sign = FuncSignature::build<uint64_t, uint64_t, uint64_t, uint64_t>();
                InvokeNode *func;
                std::vector<x86::Gp> gprs;
                x86::Gp ret;
                if (op != _L_NONE)
                    ret = a->new_gp64();
                if (PTR->skipcheck) {
                    _ASM__constructArgsCall(&PTR->EXPR, &gprs, scope);
                    a->invoke(Out(func), lua_getPtr(*(Values*)PTR->a), sign);
                    _ASM__bindArguments(gprs, func);
                } else {
                    // Either way it are a object call or a direct search call
                    if (objectName.key != _L_NONE) { // A object
                        std::string objectNameString = std::string(objectName._data.begin(),objectName._data.end());
                        if (ObjectFuncIds.find(objectNameString) == ObjectFuncIds.end()) {
                            m_LuaErrorHandler->reportError(_lua_es_NotCorrect, 0, "Invalid object name: "+objectNameString);
                            m_LuaErrorHandler->reportWarning(_lua_es_UnknownDataIdx, 0, "Skipping object execution.");
                            _ASM__doCrash(_lua_es_InvalidUsage);
                        } else {
                            std::unordered_map<std::string, uint64_t> *functions = &ObjectFuncIds.at(objectNameString);
                            if (PTR->ATTRIB && !PTR->addr->needToResolveAddr()) {
                                uint64_t funcPtr = 0x0ULL;
                                std::string fName = PTR->addr->getHeaderVarString();
                                try {
                                    funcPtr = functions->at(fName);
                                } catch (std::out_of_range &e) {
                                    m_LuaErrorHandler->reportWarning(_lua_es_NonFunction, 0, "Object's required function doesn't exist!");
                                    m_LuaErrorHandler->reportWarning(_lua_es_NonFunction, 0, "Object name: "+objectNameString+"; func name: "+fName);
                                }
                                // Self..
                                LuaLexFrame SELF(_L_PATH);
                                LuaLexFrame fPtr = *PTR->addr->getHeader();
                                lua_AddrPath *path = new lua_AddrPath();
                                path->assignNewAddr(std::vector<LuaLexFrame>({fPtr}));
                                path->getBack()->_LK = true;
                                SELF.addr = path;
                                SELF.ATTRIB = 0;
                                lua_Expression EXPR = _CPP__insertToFirstPosition(std::vector<LuaLexFrame>{SELF}, &PTR->EXPR);
                                // Organize
                                _ASM__constructArgsCall(&EXPR, &gprs, scope);
                                a->invoke(Out(func), funcPtr, sign);
                                _ASM__bindArguments(gprs, func);
                            } else {
                                // Address to resolve?
                            }
                        }
                    } else {
                        // Search for the function
                        x86::Gp path = a->new_gp64();
                        Operand rpath = _ASM__getPathToSelGp(PTR->addr->getData(), path, scope);
                        _ASM__constructArgsCall(&PTR->EXPR, &gprs, scope);
                        if (rpath.is_mem()) {
                            a->emit(x86::Inst::kIdMov, path, rpath); // Always indexed in x86::Compiler mode
                        } else {
							if (!rpath.is_gp64()) {
								abort();
							}
							if (path == rpath.as<x86::Gp>())
								_ASM__unmaskReg(rpath.as<x86::Gp>());
                        }
                        a->invoke(Out(func), rpath.as<x86::Gp>(), sign);
                        _ASM__bindArguments(gprs, func);
                    }
                }
                if (op != _L_NONE) {
                    func->set_ret(0, ret);
                    asmjit::Operand res = _ASM__runOpCode(op, specialValue.first ? specialValue.second : _ASMH__allocNewRegIfNeeded(&toRet), ret, specialValue.first, true);
                    if (res.is_vec128()) {
                        if (!_CPP__areThereOpInstruction(k, pos+1).first && saveSpecificallyTo.first) {
                            // Forced save
                            a->movd(saveSpecificallyTo.second, x86::Vec::make_v128(res.id()));
                        } else {
                            if (!_CPP__areThereOpInstruction(k, pos+1).first) {
                                a->movd(_ASMH__allocNewRegIfNeeded(&toRet), x86::Vec::make_v128(res.id()));
                            } else
                                specialValue = {true, res.as<x86::Gp>()};
                        }
                    } else {
                        a->mov(_ASMH__allocNewRegIfNeeded(&toRet), x86::Gp::make_r64(res.id()));
                    }
                } else {
                    func->set_ret(0, _ASMH__allocNewRegIfNeeded(&toRet));
                }
                specialValue = {false, x86::noReg};
                break;
            }
            case _L_PATH: {
                x86::Gp path = a->new_gp64();
                Operand rPathO = _ASM__getPathToSelGp(PTR->addr->getData(), op == _L_NONE ? _ASMH__allocNewRegIfNeeded(&toRet) : path, scope, (!_CPP__existsMoreOnWay(k, pos) && getPointerInsteadofRawD) || PTR->rawPointer, true);
                if (rPathO.is_gp64() && rPathO.as<x86::Gp>() != path && op == _L_NONE) {
                    path = rPathO.as<x86::Gp>();
					toRet = path;
                    lastOperandIsLocal = true;
                }
                if (rPathO.is_mem()) { // Local
                    a->emit(x86::Inst::kIdMov, _CPP__existsMoreOnWay(k, pos) ? path : _ASMH__allocNewRegIfNeeded(&toRet), rPathO);
					if (toRet == x86::noReg) {
						toRet = path;
					}
                } else {
                    if (noTag || (static_cast<_Lua_Lex_Keys>(PTR->toTypeConvert) == _L_CVT_DOUBLE || static_cast<_Lua_Lex_Keys>(PTR->toTypeConvert) == _L_CVT_INTEGER))
                        _ASM__unmaskReg(path);
                }
                bool cvt = false; // New flag for integer convertion
                _Lua_Lex_Keys toCvt = static_cast<_Lua_Lex_Keys>(PTR->toTypeConvert);
                x86::Vec vc0;
                asmjit::Reg gen0;
                switch (toCvt) {
                    case _L_CVT_DOUBLE: {
                        vc0 = a->new_vec128();
                        a->cvtsi2sd(vc0, path);
                        gen0 = vc0;
                        break;
                    }
                    case _L_CVT_INTEGER: {
                        vc0 = a->new_vec128();
                        a->movd(vc0, path);
                        a->cvtsd2si(path, vc0);
                        cvt = true;
                        gen0 = path;
                        break;
                    }
                    default: {
						gen0 = rPathO.is_gp64() ? rPathO.as<x86::Gp>() : x86::Gp();
						break;
					}
                }
                if (op != _L_NONE) {
                    asmjit::Reg res = _ASM__runOpCode(op, specialValue.first ? specialValue.second : _ASMH__allocNewRegIfNeeded(&toRet), gen0, specialValue.first || !lastOperandIsLocal, !cvt);
                    if (res.is_vec128()) {
                        if (!_CPP__areThereOpInstruction(k, pos+1).first && saveSpecificallyTo.first) {
                            a->movd(saveSpecificallyTo.second, x86::Vec::make_v128(res.id()));
                        } else {
                            if (!_CPP__areThereOpInstruction(k, pos+1).first) {
                                a->movd(_ASMH__allocNewRegIfNeeded(&toRet), x86::Vec::make_v128(res.id()));
                            } else {
                                specialValue = {true, res};
                                goto _BREAK;
                            }
                        }
                    } else {
                        x86::Gp resGp = x86::Gp::make_r64(res.id());
                        if (resGp != toRet) {
                            if (!_CPP__areThereOpInstruction(k, pos+1).first && saveSpecificallyTo.first) {
								a->mov(saveSpecificallyTo.second, resGp);
                            } else {
                                if (!_CPP__areThereOpInstruction(k, pos+1).first) {
                                    a->mov(_ASMH__allocNewRegIfNeeded(&toRet), resGp);
                                }
                            }
                        }
                    }
                    op = _L_NONE;
                }
                specialValue = {false, x86::noReg};
                _BREAK: // genious move (the most stupid move ever)
                break;
            }
            case _L_STRING: {
                x86::Gp r0;
                if (!_CPP__areThereOpInstruction(k, pos+1).first && op == _L_NONE) 
                    goto dataContainetFill;
                r0 = op == _L_NONE ? _ASMH__allocNewRegIfNeeded(&toRet) : a->new_gp64();
                a->mov(r0, (uint64_t)lua_makeVar(PTR->a, LuaString));
                if (op != _L_NONE) {
                    asmjit::Reg res = _ASM__runOpCode(op, specialValue.first ? specialValue.second : toRet, r0, false, false);
                    x86::Gp resGp = x86::Gp::make_r64(res.id());
                    if (toRet != resGp) {
                        a->mov(toRet, resGp);
                    }
                    op = _L_NONE;
                } else {
                    if (!_CPP__areThereOpInstruction(k, pos+1).first) {
                        dataContainetFill:
                        // Maybe use dataContainer
                        dataContainer = Imm(lua_makeVar(PTR->a, LuaString));
                    }
                }
                specialValue = {false, x86::noReg};
                break;
            }
            case _L_TRUE: {
                x86::Gp r0 = op == _L_NONE ? _ASMH__allocNewRegIfNeeded(&toRet) : a->new_gp64();
                a->mov(r0, 0x000000000000001ULL);
                if (op != _L_NONE) {
                    asmjit::Reg res = _ASM__runOpCode(op, specialValue.first ? specialValue.second : toRet, r0, !specialValue.first || !lastOperandIsLocal, false);
                    lastOperandIsLocal = false;
                    x86::Gp resGp = x86::Gp::make_r64(res.id());
                    if (toRet != resGp) {
                        a->mov(toRet, resGp);
                    }
                    op = _L_NONE;
                } else {
                    if (!_CPP__areThereOpInstruction(k, pos+1).first) {
                        // Maybe use dataContainer
                        dataContainer = Imm(1);
                    }
                }
                specialValue = {false, x86::noReg};
                break;
            }
            case _L_FALSE: {
                x86::Gp r0 = op == _L_NONE ? _ASMH__allocNewRegIfNeeded(&toRet) : a->new_gp64();
                a->xor_(r0, r0);
                if (op != _L_NONE) {
                    asmjit::Reg res = _ASM__runOpCode(op, specialValue.first ? specialValue.second : toRet, r0, !specialValue.first || !lastOperandIsLocal, false);
                    lastOperandIsLocal = false;
                    x86::Gp resGp = x86::Gp::make_r64(res.id());
                    if (toRet != resGp) {
                        a->mov(toRet, resGp);
                    }
                    op = _L_NONE;
                } else {
                    if (!_CPP__areThereOpInstruction(k, pos+1).first) {
                        dataContainer = Imm(0);
                    }
                }
                specialValue = {false, x86::noReg};
                break;
            }
            case _L_NUMBER: {
                if (PTR->ATTRIB) { // double
                    double num = std::stod(std::string(PTR->_data.begin(), PTR->_data.end()));
                    uint64_t rNum = 0x0ULL;
                    memcpy(&rNum, &num, 8);
                    if (op != _L_NONE) {
                        x86::Gp helper = a->new_gp64();
                        x86::Vec helper1 = a->new_vec128();
                        a->mov(helper, rNum);
                        a->movd(helper1, helper);
                        asmjit::Reg res = _ASM__runOpCode(op, specialValue.first ? specialValue.second : toRet, helper1, !specialValue.first || !lastOperandIsLocal, false);
                        lastOperandIsLocal = false;
                        specialValue.first = true;
                        specialValue.second = res;
                        op = _L_NONE;
                    } else {
                        if (_CPP__areThereOpInstruction(k, pos+1).first) {
                            x86::Gp helper = a->new_gp64();
                            x86::Vec helper1 = a->new_vec128();
                            a->mov(helper, rNum);
                            a->movd(helper1, helper);
                            specialValue.first = true;
                            specialValue.second = helper1;
                        } else {
                            dataContainer = Imm(rNum);
                            specialValue = {false, x86::noReg};
                        }
                    }
                } else { // integer
                    uint64_t val = ((noTag ? 0x0ULL : (uint64_t)0x7FF8000000000000ULL) | (uint64_t)std::stoi(std::string(PTR->_data.begin(), PTR->_data.end())));
                    if (op != _L_NONE) {
                        x86::Gp int0 = a->new_gp64();
                        a->mov(int0, val & PTR_MASK);
                        asmjit::Reg res = _ASM__runOpCode(op, specialValue.first ? specialValue.second : toRet, int0, !specialValue.first || !lastOperandIsLocal, false);
                        lastOperandIsLocal = false;
                        if (res.is_vec128()) {
                            if (!_CPP__areThereOpInstruction(k, pos+1).first && saveSpecificallyTo.first) {
                                a->movd(saveSpecificallyTo.second, x86::Vec::make_v128(res.id()));
                            } else {
                                specialValue.first = true;
                                specialValue.second = res;
                            }
                        }
                        op = _L_NONE;
                    } else {
                        if (_CPP__areThereOpInstruction(k, pos+1).first) {
                            a->mov(_ASMH__allocNewRegIfNeeded(&toRet), val & PTR_MASK); // unmask it if theres a instruction after this.
                            specialValue = {false, x86::noReg};
                        } else {
                            dataContainer = Imm(val);
                            specialValue = {false, x86::noReg};
                        }
                        
                    }
                }
                break;
            }
            default: {
                // Couldn't know what to do..
                break;
            }
        }
        pos++;
    }
}
