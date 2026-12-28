#include "lua.hpp"
#include "cllex.hpp"
#include <asmjit/core/builder.h>
#include <asmjit/core/codeholder.h>
#include <asmjit/core/compiler.h>
#include <asmjit/core/emitter.h>
#include <asmjit/core/errorhandler.h>
#include <asmjit/core/func.h>
#include <asmjit/core/globals.h>
#include <asmjit/core/operand.h>
#include <asmjit/core/virtmem.h>
#include <asmjit/x86/x86builder.h>
#include <asmjit/x86/x86globals.h>
#include <asmjit/x86/x86operand.h>
#include <cstddef>
#include <luaconf.h>
#include <random>
#include <sys/mman.h>
#include <asmjit/core.h>
#include <asmjit/x86.h>
#include <asmjit/host.h>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <cstring>
#include <iostream>
#include <ostream>
#include <sys/types.h>
#include "ltable.hpp"
#include "cljit.hpp"
#include "clregalloc.hpp"
#include "clobject.hpp"
#include "clcompiledcodec.hpp"

// This runs on duct tapes, if you remove one this wont work..

using namespace asmjit;
using namespace asmjit::x86;

asmjit::x86::Gp RR = x86::noReg;
CL_RegisterAllocator *R = nullptr;
asmjit::x86::Compiler *a = nullptr;
CL_LocalsAllocator *LA = nullptr;

JitRuntime rt;

Values *__ASM_F_ALLOCATEMORESPACEFORARRAYINTABLE_PTR(lua_Table *T, uint64_t S, Values X) {
    uint32_t num = T->asize;
    for (;;) {
        if (num < S) {
            num = num * num;
        } else {
            break;
        }
    }
    //Got num. Now alloc that count
    void *MEM = mmap(nullptr, num, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    memcpy(MEM, T->array, T->asize);
    free((void*)T->array);
    T->array = (Values*)MEM;
    return &T->array[S];
}

Values __ASM_F_ALLOCATEMORESPACEFORARRAYINTABLE(lua_Table *T, uint64_t S, Values X) {
    uint32_t num = T->asize;
    for (;;) {
        if (num < S) {
            num = num * num;
        } else {
            break;
        }
    }
    //Got num. Now alloc that count
    void *MEM = mmap(nullptr, num, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0);
    memcpy(MEM, T->array, T->asize);
    free((void*)T->array);
    T->array = (Values*)MEM;
    return T->array[S];
}

TString *__ASM_F_STRINGMANIPULATOR_CONCAT(Values *a0, TString *b) {
    //TString *a, TString *b
    //TString *a = returnIndexOfStringPTR(_a);
    //TString *b = returnIndexOfStringPTR(_b);
    TString *a = (TString*)lua_getPtr(*a0);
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
    return OBJ; //More portable usage.
}

std::string convertCounterIdToUniqueRegIdString(uint64_t _z) {
    switch (_z) {
        case 0: return "rdi";
        case 1: return "rsi";
        case 2: return "rdx";
    }
    return "NULL0";
}

// Some helpers to research variables in a function from arguments
uint8_t searchForValuesOutSideNestedFunc(std::string stringID, lua_Scope *T) {
    //Returns a int8 which should decide which memmap we must use
    //The int64 is the offset
    /*
     * 0: Script Local Map
     * 1: 'this' Function map
     * 2: Upper Function map
     */
    uint8_t mapid = 0x01;
    bool _on_final_scope = false;
    lua_Scope *actual = T;
    bool _reached_limit = false;
    while (true) {
        if (actual->_001) { // Found header.
            //mapid = 0x02; //It has reached the limit, but not to research the variable.
            _reached_limit = true;
        } else if (actual->_002) {
            // Can not go any further. Select this map, and if cant find, search on m_General
            mapid = 0x00;
            _on_final_scope = true;
        }
        if (actual->symbols.find(stringID) != actual->symbols.end()) {
            //Found
            return mapid;
        } else {
            if (!_on_final_scope) {
                if (actual->rSCOPE != nullptr) {
                    actual = actual->rSCOPE;
                    if (_reached_limit) {
                        mapid = 0x02;
                    }
                } else {
                    _on_final_scope = true;
                    //goto _S_GEN;
                }
            } else { // _on_final_scope == true
                //_S_GEN:
                return mapid;
            }
        }
    }
}


//(std::vector<LuaLexFrame> *Keys, LuaTableBase *ENV, uint32_t _LINES, uint32_t &pos) {
void lua_CheckIfOnList(const std::string it, std::vector<std::string> *TR) {
    for (std::string &q: *TR) {
        if (q == it)
            return;
    }
    TR->push_back(it);
}




void updateVariablesTypes(lua_Scope *SCP) {
    
}

std::string preCmpPath(LuaLexFrame path) {
    std::string toRet;
    for (LuaLexFrame &i: *path.addr->getData()) {
        if (i.key == _L_VARNAME)
            toRet.append(std::string(i._data.begin(), i._data.end()));
        if (i.key == _L_ON_TO_GO) {
            toRet.append(".");
        }
        if (i.key == _L_EXPRESSION_BRKT) {
            toRet.append("<ExpressionBracket>");
        }
    }
    return toRet;
}

std::string dumpInfoo(std::vector<LuaLexFrame> S, bool putEndNOT = false) {
    std::string _s;
    if (!putEndNOT)
        _s.append("<> ");
    for (LuaLexFrame &i: S) {
        _s.append("$[");
        _s.append(std::to_string(static_cast<int>(i.key)));
        _s.append("]");
        if (i.key == _L_CALL) {
            _s.append("::*");
            _s.append(preCmpPath(i));
            _s.append("::");
        }
        if (i.key == _L_PATH) {
            _s.append("::");
            _s.append(preCmpPath(i));
            _s.append(":: ");
            goto _cnt;
        }
        if (i.key == _L_NUMBER) {
            _s.append(":num(");
            _s.append(std::string(i._data.begin(), i._data.end()));
            _s.append(") ");
        }
        if (!i.keystring.empty()) {
            _s.append("<");
            _s.append(i.keystring);
            _s.append(">");
            if (i.EXPR.size() > 0)
                _s.append("&");
            else
                _s.append(" ");
        } else {
            if (i.EXPR.size() > 0)
                _s.append("&");
            else
                _s.append(" ");
        }
        if (i.EXPR.size() > 0) {
            _s.append("{");
            int64_t pos = 0;
            for (std::vector<LuaLexFrame> &x: i.EXPR) {
                _s.append(" POS::");
                _s.append(std::to_string(pos));
                _s.append("{");
                _s.append(dumpInfoo(x, true));
                _s.append("}");
                pos++;
            }
            _s.append("}");
        }
        _cnt:
        asm volatile ( "nop" );
    }
    if (!putEndNOT)
        _s.append(" <>END");
    return _s;
}

x86::Gp _HELPER_PARSEREGISTER_FROMOFFSET(uint32_t crt) {
    switch (crt) {
        case 1:
            return x86::rdi;
        case 2:
            return x86::rsi;
        case 3:
            return x86::rcx;
    }
    return x86::noReg;
}

std::vector<uint64_t> localVariablesCountST = {};

// Translates from LuaLexFrame keys to compatible scope mode. Which can be used for optimizations and for making ASM code easier.
// When this reaches a function, this will ONLY ignore that part and call it self to build.
std::vector<lua_biOpCode> lua_B_F_OP(std::vector<LuaLexFrame> *Keys, uint32_t *pos, lua_Scope *bulldozer, bool _ONLYFUNC, bool _INSIDEAFUNC) {
    // If _ONLYFUNC then it should start on _L_F_ARGS_END
    std::cout << "KEYS UNOPTIMIZED: " << Keys->size() << " ;;;";
    std::string _c2 = dumpInfoo(*Keys);
    std::cout << _c2 << std::endl;
    std::vector<LuaLexFrame> updated = analizeNupdateConstantsNvars(Keys);
    std::cout << "KEYS OPTIMIZED: " << updated.size() << " ;;;";
    std::string _c = dumpInfoo(updated);
    std::cout << _c << std::endl;
    Keys = &updated;
    std::vector<lua_biOpCode> opcodes;
    opcodes.reserve(64); // Prevent reallocation-triggered copies of partially-init opcodes
    uint16_t scope = 0;
    uint16_t _to_close_args = 0;
    SymbolTable *t_ = &bulldozer->symbols;
    lua_biOpCode cache2;
    lua_Scope *block0 = bulldozer; //Must be created one.
    block0->rSCOPE = nullptr;
    //lock0->lSCOPE = new lua_Scope();
    lua_Scope *_LastBLOCK = block0;
    std::vector<LuaLexFrame> cache;
    std::vector<LuaLexFrame> cache3;
    std::vector<std::string> toRecover; //If not found on actual function search into builder's func map
    bool _decL_S = false;
    bool _declr_L = false;
    bool _declr_sto = false;
    uint64_t *_dir = nullptr;
    bool _for_declr_got = false;
    int16_t _to_close_table = 0;
    uint64_t _m_offset = 0;
    bool _table_Start = false;
    std::vector<LuaLexFrame> _subTable;
    bool _B_D_F = false;
    bool _D_F_I = false;
    bool _F_F_0 = false;
    bool _D_I_T = false;
    bool _D_S_0 = false;
    bool _IF = false;
    bool _FOR = false;
    bool _ELSE = false;
    bool _ELSEIF = false;
    bool _LOCALDEFINED = false;
    uint32_t base_scope = 0;
    uint32_t cnt_scope = 0;
    uint32_t to_reserv = 0;
    LuaLexFrame _LAST_FRAME;
    LuaLexFrame _FRM;
    LuaLexFrame _CODENAME(_L_NONE);
    uint64_t localVarsCount = 0;
    //pos--;
    uint32_t _pos_lastscope = 0;
    if (_ONLYFUNC) {
        // Allocate space for args.
        for (auto &e: bulldozer->symbols) {
            base_scope++;
        }
    }
    bool _F_F_U = false;
    //a->mov(x86::rdi, (uint64_t)_CACHE0);
    std::vector<LuaLexFrame> _C_C_;
    uint16_t t = 1;
    for (LuaLexFrame &K: *Keys) {
        t++;
    }
    while (true) {
        try {
            _FRM = Keys->at(*pos);
        } catch (std::out_of_range &e) {
            goto _TERM_;
        }
        // Thertiary
        if (_table_Start) {
            // Contents must go to the _subTable array, so we can build it with a optional pointer in online assembly (For function)
            _subTable.push_back(_FRM);
            if (_FRM.key == _L_TABLE_START) {
                _to_close_table++;
            }
            if (_FRM.key == _L_TABLE_END) {
                if (_to_close_table == 0) {
                    //CRASH
                }
                _to_close_table--;
                if (_to_close_table <= 0) {
                    _table_Start = false;
                    continue;
                }
            }
            continue;
        }
        // Secondary
        switch (_FRM.key) {
			case _L_DECLINEVARSAVE: {
				_LastBLOCK->saveVarsACT = false;
				break;
			}
            case _L_NOP: {
                lua_biOpCode nop;
                nop.OPCODE = l_b_o_c_NOP;
                opcodes.push_back(nop);
                break;
            }
            case _L_BlockEnd: {
                if (_decL_S) {
                    // Crash
                }
                lua_biOpCode c;
                c.OPCODE = l_b_o_c_SCE;
                opcodes.push_back(c);
                
                // Function attributes should be given to compiler, so returning opcodes without memory check is obsolete.
                /*if (_ONLYFUNC) {
                    return opcodes;
                }*/
                // Reverse to blockstart.
                t_ = &_LastBLOCK->rSCOPE->symbols;
                _LastBLOCK = _LastBLOCK->rSCOPE;
                break;
            }
            case _L_BlockStart: {
                lua_biOpCode c;
                c.OPCODE = l_b_o_c_SCP;
                //Create new scope and allocate.
                lua_Scope *nsc = new lua_Scope();
                nsc->rSCOPE = _LastBLOCK;
                nsc->symbols = std::unordered_map<std::string, lua_localSymbol>();
                _LastBLOCK->lSCOPE.push_back(nsc);
                t_ = &nsc->symbols;
                nsc->base_slot = _LastBLOCK->base_slot+_LastBLOCK->count;
                nsc->count = 0;
                _LastBLOCK = nsc;
                c.SCOPE = nsc;
                opcodes.push_back(c);
                break;
            }
            case _L_EXPRESSION: {
                // Unique key, maybe it are for IF or FOR methods.
                lua_biOpCode rle;
                if (_FOR) {
                    rle.OPCODE = l_b_o_c_FOR;
                    _FOR = false;
                } else if (_ELSEIF) {
                    rle.OPCODE = l_b_o_c_ELS;
                    _ELSEIF = false;
                } else {
                    rle.OPCODE = l_b_o_c_RLE;
                }
                rle.p = _FRM.EXPR;
                opcodes.push_back(rle);
                break;
            }
            case _L_DECLR_PLUS_DATA: {
                if (_FRM.local) {
                    _LOCALDEFINED = true;
                    if (!_FRM.multipleway) {
                        LuaLexFrame HEADER = *_FRM.addr->getHeader();
                        size_t slot = (_LastBLOCK->base_slot+_LastBLOCK->count+1)*8;
                        _LastBLOCK->count++;
                        lua_localSymbol o;
                        localVarsCount++;
                        o.slot = slot;
                        o.qID = 2;
                        o.id = std::string(HEADER._data.begin(), HEADER._data.end());
						o.located = {x86::noReg, x86::Mem()};
                        _LastBLOCK->symbols.insert(std::pair<std::string, lua_localSymbol>(std::string(HEADER._data.begin(), HEADER._data.end()), o));
                        _m_offset = slot;
                        if (slot >= to_reserv)
                            to_reserv = slot;
                        // Include raw data
                        lua_biOpCode c;
                        c.OPCODE = l_b_o_c_STO;
                        c.p = _FRM.EXPR;
                        c.toMemOffset = _m_offset;
						c.ptr = &(_LastBLOCK->symbols.at(std::string(HEADER._data.begin(), HEADER._data.end())).id);
                        opcodes.push_back(c);
                    } else {
                        uint64_t _startpointmem = 0;
                        uint64_t _endpointmem = 0;
                        for (LuaLexFrame &HEADER: _FRM.EXPR_BRKT) { // Theres only labels.
                            size_t slot = (_LastBLOCK->base_slot+_LastBLOCK->count+2)*8;
                            if (_startpointmem == 0)
                                _startpointmem = slot;
                            _LastBLOCK->count = _LastBLOCK->count + 1;
                            lua_localSymbol o;
                            o.slot = slot-8;
                            o.qID = 2;
							o.located = {x86::noReg, x86::Mem()};
                            o.id = std::string(HEADER._data.begin(), HEADER._data.end());
                            _LastBLOCK->symbols.insert(std::pair<std::string, lua_localSymbol>(std::string(HEADER._data.begin(), HEADER._data.end()), o));
                            if (slot >= to_reserv)
                                to_reserv = slot;
                            _endpointmem = slot+8;
                        }
                        lua_biOpCode c;
                        c.OPCODE = l_b_o_c_STM;
                        c.p = _FRM.EXPR;
                        c.size = _endpointmem;
                        c.toMemOffset = _startpointmem;
                        c.fixedaddr = (_endpointmem - _startpointmem)*8;
                        c.ATR = 1;
                        opcodes.push_back(c);
                    }
                } else {
                    lua_biOpCode c;
                    c.OPCODE = l_b_o_c_DEC;
                    c.LLF = *_FRM.addr->getData();
                    c.p = _FRM.EXPR;
                    opcodes.push_back(c);
                }
                break;
            }
            case _L_RETURN: {
                lua_biOpCode c;
                c.OPCODE = l_b_o_c_RET;
                c.ATR = _FRM.ATTRIB;
                c.LLF = _FRM.EXPR_BRKT;
                opcodes.push_back(c);
                break;
            }
            case _L_NEWLINE: {
                lua_biOpCode c;
                c.OPCODE = l_b_o_c_SSE;
                opcodes.push_back(c);
                break;
            }
            case _L_SEPARATOR: {
                _L_SEPARATOR_CODE:
                lua_biOpCode c;
                c.OPCODE = l_b_o_c_SSE;
                opcodes.push_back(c);
                break;
            }
            case _L_TABLE_START: {
                if (!_table_Start) {
                    _table_Start = true;
                    _to_close_table++;
                }
                _subTable.push_back(_FRM);
                break;
            }
            case _L_TABLE_END: {
                // Push _subTable to be an dynamic object. Also, with the scope for dynamic variables placement (Online)
                lua_biOpCode t;
                t.OPCODE = l_b_o_c_TBL;
                t.SCOPE = _LastBLOCK;
                t.LLF = _subTable;
                _subTable.clear();
                opcodes.push_back(t);
                break;
            }
            case _L_FUNCTION: {
                if (_FRM.ATTRIB > 0) {
                    lua_Expression args = _FRM.EXPR;
                    lua_Scope *startPoint = new lua_Scope();
                    startPoint->lSCOPE = std::vector<lua_Scope*>();
                    startPoint->rSCOPE = _LastBLOCK;
                    uint32_t _current = 0;
                    uint32_t _counter2 = 0;
                    int32_t rdiPos = 0;
                    int32_t rsiPos = 0;
                    for (std::vector<LuaLexFrame> &arg: args) {
                        if (arg.size() == 0)
                            continue;
                        LuaLexFrame *_LABEL = &arg.at(0);
                        if (_LABEL->key == _L_PATH) { // It can't be _L_VARNAME as we compiled the entire opcodes vector to erradicate manual=>0 keys
                            if (_LABEL->addr->needToResolveAddr()) {
                                m_LuaErrorHandler->reportError(_lua_es_InvalidUsage, 0, std::string("Only one variable is allowed per comma, not a full statement."));
                                m_LuaErrorHandler->setFatal(true);
                                return std::vector<lua_biOpCode>();
                            }
                            LuaLexFrame *LABEL = _LABEL->addr->getHeader();
                            ///
                            lua_localSymbol sym;
                            if (_current < 3) {
                                sym.qID = 2;
                                sym.slot = (_current)*8;
                            } else {
                                sym.qID = 9;
                                sym.slot = _counter2*8;
                                _counter2++;
                            }
                            sym.id = _LABEL->addr->getHeaderVarString();
                            sym.located = {x86::noReg, x86::Mem()};
                            sym.cacheReg = UINT8_MAX;
                            startPoint->symbols.insert(std::pair<std::string, lua_localSymbol>(sym.id, sym));
                            startPoint->varPositions[sym.id] = sym.slot;
                            _current++;
                        }
                    }
                    startPoint->lvl = _current;
                    startPoint->toEXbytes = _current*8;
                    startPoint->base_slot = 0;
                    startPoint->count = _current;
                    startPoint->argPos = _helperLua_ArgsPos{0,8};
                    if (!_ONLYFUNC)
                        startPoint->rSCOPE->_001 = true;
                    //pos++;
                    uint32_t _cPos = 0;
                    std::vector<lua_biOpCode> *OPC = new std::vector<lua_biOpCode>(lua_B_F_OP(&_FRM.EXPR_BRKT, &_cPos, startPoint, true, _INSIDEAFUNC));
                    lua_biOpCode op;
                    op.OPCODE = l_b_o_c_FUN;
                    op.FuncPTR2 = OPC;
                    op.SCOPE = startPoint;
                    op.path = _FRM.addr;
                    op.ATR = _FRM.ATTRIB;
                    op._F_LOCAL = _FRM.local;
					if (_FRM.local) {
						size_t slot = (_LastBLOCK->base_slot+_LastBLOCK->count+1)*8;
						_LastBLOCK->count++;
						lua_localSymbol sym;
						sym.id = _FRM.addr->getHeaderVarString();
						sym.qID = 2;
						sym.located = {x86::noReg, x86::Mem()};
						sym.slot = slot;
						_LastBLOCK->symbols.insert({sym.id, sym});
						if (slot >= to_reserv)
							to_reserv = slot;
						op.toMemOffset = slot;
					}
                    opcodes.push_back(op);
                } else {
                    // How tf did this occur?
                    
                }
                break;
            }
            case _L_OBJECTCODENAME: {
                _CODENAME = _FRM;
                break;
            }
            case _L_CALL: {
                lua_biOpCode c;
                if (_FRM.ATTRIB == 0) {
                    std::vector<LuaLexFrame> _vct;
                    LuaLexFrame Path;
                    Path.addr = _FRM.addr;
                    Path.key = _L_PATH;
                    _vct.push_back(Path);
                    c.LLF = std::move(_vct);
                    c.ATR = 0;
                    std::cout << std::dec << _FRM.a << std::endl;
                    c.fixedaddr = _FRM.skipcheck ? ((uint64_t)_FRM.a) : 0;
                    if (_CODENAME.key != _L_NONE) {
                        std::string *str = new std::string();
                        str->append(std::string(_CODENAME._data.begin(), _CODENAME._data.end()));
                        c.ptr = str; // Assign a new.
                        _CODENAME = LuaLexFrame(_L_NONE);
                    }
                } else {
                    c.ATR = 1;
                    c.LLF = _FRM.EXPR_BRKT; // Raw form.
                }
                c.OPCODE = l_b_o_c_CFN;
                c.p = _FRM.EXPR;
                opcodes.push_back(c);
                break;
            }
            case _L_F_ARGS_END: {
                break;
            }
            case _L_FOR: {
                // Using FOR keyword is an direct usage of Locals.
                _LOCALDEFINED = true;
                lua_biOpCode c;
                // INITIALIZE NEW SCOPE.
                //Create new scope and allocate.
                lua_Scope *nsc = new lua_Scope();
                nsc->rSCOPE = _LastBLOCK;
                nsc->symbols = std::unordered_map<std::string, lua_localSymbol>();
                _LastBLOCK->lSCOPE.push_back(nsc);
                t_ = &nsc->symbols;
                nsc->base_slot = _LastBLOCK->base_slot+_LastBLOCK->count;
                nsc->count = 0;
                _LastBLOCK = nsc;
                c.SCOPE = nsc;
                // The first two variables (Might be one...) can be saved as stack mem slot!
                LuaLexFrame *_tS0 = nullptr;
                LuaLexFrame *_tS1 = nullptr;
                if (_FRM.EXPR.size() > 0) {
                    LuaLexFrame *_s0 = nullptr;
                    try {
                        _s0 = &_FRM.EXPR.at(0).at(0);
                    } catch (std::out_of_range &e) {
                        m_LuaErrorHandler->reportError(_lua_es_InvalidUsage, 0, std::string("Internal error. Bad code for _L_FOR. Not known variable."));
                        m_LuaErrorHandler->setFatal(true);
                        return std::vector<lua_biOpCode>();
                    }
                    if (_s0->key == _L_PATH) {
                        //Save this.
                        _tS0 = _s0;
                        LuaLexFrame HEADER = *_s0->addr->getHeader();
                        size_t slot = (_LastBLOCK->base_slot+_LastBLOCK->count+1)*8;
                        _LastBLOCK->count++;
                        localVarsCount++;
                        lua_localSymbol o;
                        o.slot = slot;
                        o.qID = 2;
                        o.id = std::string(HEADER._data.begin(), HEADER._data.end());
                        t_->insert(std::pair<std::string, lua_localSymbol>(std::string(HEADER._data.begin(), HEADER._data.end()), o));
                        _m_offset = slot;
                        if (slot >= to_reserv)
                            to_reserv = slot;
                        c.ptr = (void*)returnCompiledString(std::string(HEADER._data.begin(), HEADER._data.end()));
                    }
                    std::vector<LuaLexFrame> *_s1 = nullptr;
                    try {
                        _s1 = &_FRM.EXPR.at(1);
                    } catch (std::out_of_range &e) {
                        goto _ENDZONE;
                    }
                    if (_s1->size() > 0) {
                        LuaLexFrame *_s2 = nullptr;
                        LuaLexFrame *_s3 = nullptr;
                        try {
                            _s2 = &_s1->at(0);
                        } catch (std::out_of_range &e) {
                            goto _ENDZONE;
                        }
                        try {
                            _s3 = &_s1->at(1);
                        } catch (std::out_of_range &e) {
                            goto _ENDZONE;
                        }
                        if (_s2->key == _L_PATH && _s3->key == _L_IN) {
                            _tS1 = _s2;
                            LuaLexFrame HEADER = *_s2->addr->getHeader();
                            size_t slot = (_LastBLOCK->base_slot+_LastBLOCK->count+1)*8;
                            _LastBLOCK->count++;
                            lua_localSymbol o;
                            o.slot = slot;
                            o.qID = 2;
                            o.id = std::string(HEADER._data.begin(), HEADER._data.end());
                            t_->insert(std::pair<std::string, lua_localSymbol>(std::string(HEADER._data.begin(), HEADER._data.end()), o));
                            _m_offset = slot;
                            if (slot >= to_reserv)
                                to_reserv = slot;
                        }
                    } else {
                       // m_LuaErrorHandler->reportError(_lua_es_InvalidUsage, 0, std::string("Internal error."));
                       // m_LuaErrorHandler->setFatal(true);
                       // return std::vector<lua_biOpCode>();
                    }
                } else {
                    m_LuaErrorHandler->reportError(_lua_es_InvalidUsage, 0, std::string("Typing spec error. 'for' keyword arguments are nil!"));
                    m_LuaErrorHandler->setFatal(true);
                    return std::vector<lua_biOpCode>();
                }
                _ENDZONE:
                c.OPCODE = l_b_o_c_FOR; 
                c.p = _FRM.EXPR;
                std::vector<LuaLexFrame> toSPT;
                if (_tS0 != nullptr) {
                    toSPT.push_back(*_tS0);
                }
                if (_tS1 != nullptr) {
                    toSPT.push_back(*_tS1);
                }
                //c.LLF = toSPT; //NOTE: Obsolete toSPT
                opcodes.push_back(c);
                break; 
            }
            case _L_AND: {
                lua_biOpCode c;
                c.OPCODE = l_b_o_c_AND;
                opcodes.push_back(c);
                break;
            }
            case _L_NOT: {
                lua_biOpCode c;
                c.OPCODE = l_b_o_c_NOT;
                opcodes.push_back(c);
                break;
            }
            case _L_IF: {
                lua_biOpCode c;
                //Create new scope and allocate.
                lua_Scope *nsc = new lua_Scope();
                nsc->rSCOPE = _LastBLOCK;
                nsc->symbols = std::unordered_map<std::string, lua_localSymbol>();
                _LastBLOCK->lSCOPE.push_back(nsc);
                t_ = &nsc->symbols;
                nsc->base_slot = _LastBLOCK->base_slot+_LastBLOCK->count;
                nsc->count = 0;
                _LastBLOCK = nsc;
                c.SCOPE = nsc;
                c.OPCODE = l_b_o_c_IFS; 
                c.p = _FRM.EXPR;
                opcodes.push_back(c);
                break;
            }
            case _L_ELSE: {
                lua_biOpCode c;
                c.OPCODE = l_b_o_c_ELS;
                opcodes.push_back(c);
                break;
            }
            case _L_ELSEIF: {
                _ELSEIF = true;
                break;
            }
            /*case _L_FUNCTION: { //hate this shit
                //function.
                // <function>(a, b, c)   OR   <function> hithere(a, b, c)
                // arguments should stand as a symbol.
                _D_F_I = true;
                break;
            }*/
            default: {
                defaulty:
                //l_b_o_c_LXC : Lexical complex thing
                if (!cache.empty()) {
                    lua_biOpCode k;
                    k.OPCODE = l_b_o_c_VTN;
                    k.LLF = cache;
                    cache.clear();
                }
                lua_biOpCode c;
                c.OPCODE = l_b_o_c_LXC;
                c.KEY = _FRM.key;
                opcodes.push_back(c);
                break;
            }
        }
        *pos = *pos + 1;
        _LAST_FRAME = _FRM;
    }
    _TERM_:
    if (_INSIDEAFUNC)
        abort();
    // SPECIAL NODES
    lua_biOpCode lCf;
    lCf.ATR = _LOCALDEFINED;
    lCf.OPCODE = l_b_o_c_UPV;
    opcodes.push_back(lCf);
    // DEPENDENCIES
    lua_biOpCode dep;
    dep.OPCODE = l_b_o_c_DEP;
    if (_INSIDEAFUNC) {
        //Let's evaluate those variables which need revision
        for (const std::string &s: toRecover) {
            uint8_t pair = searchForValuesOutSideNestedFunc(s, bulldozer);
            if (pair == 0x02) {
                dep.nestedtoUpValues.push_back(s);
            }
        }
    }
    opcodes.push_back(dep);
    // MEMORY
    lua_biOpCode mem;
    mem.OPCODE = l_b_o_c_MEM;
    mem.size = to_reserv;
    opcodes.push_back(mem);
    // Update variables usage.
    //opcodes = *lua_Scope::updateHottestVariablesForKeys(block0, &opcodes);
    return opcodes;
}

std::string sGenStringLiteralRandom(const std::string P) {
    std::string _0;
    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<uint32_t> dist(0, UINT32_MAX);
    uint32_t K = dist(gen);
    ///
    _0.append(P+std::to_string(K));
    return _0;
}

lua_localSymbol *acquireVariableFromExtensionsPtr(std::string stringID, lua_Scope *T) {
    //Returns a int8 which should decide which memmap we must use
    //The int64 is the offset
    /*
     * 0: Script Local Map
     * 1: 'this' Function map
     * 2: Upper Function map
     */
    uint8_t mapid = 0x01;
    bool _on_final_scope = false;
    lua_Scope *actual = T;
    bool _reached_limit = false;
    
    while (true) {
        if (actual->symbols.find(stringID) != actual->symbols.end()) {
            return &actual->symbols.find(stringID)->second;
        } else {
            if (actual->rSCOPE != nullptr) {
                actual = actual->rSCOPE;
            } else {
                // Limit reached
                return new lua_localSymbol{0, 3, 0, "", {x86::noReg, x86::Mem()}};
            }
        }
    }
}

lua_localSymbol acquireVariableFromExtensions(std::string stringID, lua_Scope *T) {
    //Returns a int8 which should decide which memmap we must use
    //The int64 is the offset
    /*
     * 0: Script Local Map
     * 1: 'this' Function map
     * 2: Upper Function map
     */
    uint8_t mapid = 0x01;
    bool _on_final_scope = false;
    lua_Scope *actual = T;
    bool _reached_limit = false;
    
    while (true) {
        if (actual->symbols.find(stringID) != actual->symbols.end()) {
            return actual->symbols.find(stringID)->second;
        } else {
            if (actual->rSCOPE != nullptr) {
                actual = actual->rSCOPE;
            } else {
                // Limit reached
                lua_localSymbol k;
                k.qID = 3;
                //k.slot = (uint64_t)_F_ASM_NOTGUARANTEED_GETVALUE(m_General, returnCompiledString(stringID), nullptr);
                k.slot = (uint64_t)returnCompiledString(stringID);
                return k;
            }
        }
    }
}

lua_localSymbol *acquireVariableFromExtensionsPtr(TString *stringID, lua_Scope *T) {
    //Returns a int8 which should decide which memmap we must use
    //The int64 is the offset
    /*
     * 0: Script Local Map
     * 1: 'this' Function map
     * 2: Upper Function map
     */
    uint8_t mapid = 0x01;
    bool _on_final_scope = false;
    lua_Scope *actual = T;
    bool _reached_limit = false;
    
    while (true) {
        if (actual->symbols.find(std::string(stringID->data, stringID->len)) != actual->symbols.end()) {
            return &actual->symbols.find(std::string(stringID->data, stringID->len))->second;
        } else {
            if (actual->rSCOPE != nullptr) {
                actual = actual->rSCOPE;
            } else {
                // Limit reached
                return nullptr;
            }
        }
    }
}

lua_localSymbol acquireVariableFromExtensions(TString *stringID, lua_Scope *T) {
    //Returns a int8 which should decide which memmap we must use
    //The int64 is the offset
    /*
     * 0: Script Local Map
     * 1: 'this' Function map
     * 2: Upper Function map
     */
    uint8_t mapid = 0x01;
    bool _on_final_scope = false;
    lua_Scope *actual = T;
    bool _reached_limit = false;
    
    while (true) {
        if (actual->symbols.find(std::string(stringID->data, stringID->len)) != actual->symbols.end()) {
            return actual->symbols.find(std::string(stringID->data, stringID->len))->second;
        } else {
            if (actual->rSCOPE != nullptr) {
                actual = actual->rSCOPE;
            } else {
                // Limit reached
                lua_localSymbol k;
                k.qID = 3;
                k.slot = (uint64_t)stringID;//(uint64_t)_F_ASM_NOTGUARANTEED_GETVALUE(m_General, stringID, nullptr);
                return k;
            }
        }
    }
}

void _F_ASM_CRASH(const lua_ErrSignals ERR, TString *str) {
    m_LuaErrorHandler->reportError(ERR, 0, std::string(str->data, str->len));
    m_LuaErrorHandler->setFatal(true);
}

uint64_t __LEX_KEY_TO_LuaType(_Lua_Lex_Keys a, uint8_t ATTR) {
    switch (a) {
        case _L_STRING: {
            return LuaString;
        }
        case _L_INT: {
            return LuaInteger;
        }
        case _L_DOUBLE: {
            return LuaNumber;
        }
        case _L_NUMBER: {
            if (ATTR) {
                return LuaNumber;
            } else {
                return LuaInteger;
            }
        }
        case _L_BOOL: {
            return LuaBoolean;
        }
        case _L_FALSE: {
            return LuaBoolean;
        }
        case _L_TRUE: {
            return LuaBoolean;
        }
        case _L_NONE: {
            return LuaUnknown;
        }
        default: {
            m_LuaErrorHandler->reportError(_lua_es_UnknownErr, 0, std::string("Something happened but CLua can't explain."));
        }
    }
    return LuaUnknown;
}

x86::Gp _CLHASM__getGPbyNumber(uint64_t i) {
    switch (i) {
        case 0: {return x86::rdi;}
        case 1: {return x86::rsi;}
        case 2: {return x86::rdx;}
    }
    return x86::noReg;
}




// Let's abuse a own compiler bug for optimized entries!
std::unordered_map<std::string, lua_localSymbol*> _GENERAL_SAVEDVARS;
lua_localSymbol *searchSavedGeneralVars(const std::string id) {
    if (_GENERAL_SAVEDVARS.find(id) ==  _GENERAL_SAVEDVARS.end())
        return nullptr;
    return _GENERAL_SAVEDVARS.at(id);
}

static uint64_t PTRMASK = 0x0000FFFFFFFFFFFFULL;
static uint64_t CNTMASK = 0xFFFF000000000000ULL;
bool _0_0_0_CMPTIME_ASM_isScript = false;
void *_0_0_0_CMPTIME_ASM_scriptMem = nullptr;
int32_t _0_0_0_CMPTIME_ASM_localStackFrameBytes = 0;

void lua_initializeRuntime() {
    //rt = JitRuntime();
}

static std::string dumpInfo(std::vector<lua_biOpCode> S) {
    std::string _s;
    _s.append(" ");
    for (lua_biOpCode &i: S) {
        _s.append("$");
        _s.append(std::to_string(static_cast<int>(i.OPCODE)));
        //_s.append("[" + i.KEY + ";" + i.toMemOffset + "]");
        _s.append(" ");
    }
    return _s;
}

uint8_t _getForTypeExpression(lua_Expression *K) {
    /*
     * 0 = Unknown                  !!!
     * 1 = Number count             i = 0,2[,3]
     * 2 = First-way iteration      a in <>
     * 3 = Double-way iteration     a,b in <>
     */
    if (K->size() > 0) {
        std::vector<LuaLexFrame> *_v0 = &K->at(0);
        if (_v0->size() == 1) { // You cannot had a expression for 'for' like this: for a do [Be in hell.]
            // Double way iteration.
            return 3;
        }
        // Number count or First way iteration.
        LuaLexFrame *_k0 = nullptr;
        LuaLexFrame *_k1 = &_v0->at(1); // Must be 'in' or 'equal'
        switch (_k1->key) {
            case _L_IN: {
                // First way.
                return 2;
            }
            case _L_DECLR: {
                // Number count.
                return 1;
            }
            default: {
                m_LuaErrorHandler->reportError(_lua_es_UnknownDataIdx, 0, std::string("Not known: ")+std::to_string(_k1->key));
            }
        }
    }
    return 0;
}

static bool _upperVarsNotRequiredHighRegistersSlot = true;

static void dumpinf(std::vector<lua_biOpCode> *c) {
    std::cout << "BIOPCODES: ";
    for (lua_biOpCode &k: *c) {
        std::cout << "$(" << std::to_string(k.OPCODE);
        if (k.OPCODE == l_b_o_c_LXC) {
            std::cout << ";LXC=$[" << std::to_string(k.KEY) << "]) ";
        } else if (k.OPCODE == l_b_o_c_UPV) {
            std::cout << ";SlotsAsRegisters=" << (k.ATR ? "true" : "false") << ") ";
        } else {
            std::cout << ") ";
        }
    }
    std::cout << '\n';
    
}

/*
 * Closures type:
 * 1: IF
 * 2: FOR
 * 3: WHILE
 * 4: REPEAT
 */

struct _closure_helper {
    x86::Gp mainReg;
    x86::Gp cmpReg;
    x86::Gp stepReg;
    uint8_t closureType = 0;
    int64_t toCmp_ = 0;
    int64_t step_ = 0;
    TString *_vName;
    int64_t mainReg_HSV = 0;
};

static std::string dumpinf1(std::vector<LuaLexFrame> *c) {
    std::string q0 = "";
    std::cout << "EvaluateExpression: ";
    for (LuaLexFrame &k: *c) {
        q0.append("$[");
        q0.append(std::to_string(k.key));
        q0.append("]; ");
    }
    return q0;
}


class CL_ErrHandler: public ErrorHandler {
public:
    void handle_error(Error err, const char* msg, BaseEmitter *origin) override {
        m_LuaErrorHandler->reportError(_lua_es_compilerError, 0, "Compiler error!");
        m_LuaErrorHandler->reportError(_lua_es_compilerError, 0, msg);
    }
};

x86::Gp stackFrame0_TEST;

void _ASM__allocateArguments(x86::Compiler *cc, lua_Scope *scope, FuncNode *func) {
    // If building a function, their arguments should be allocated and built so-on
    int64_t offset = 0;
    x86::Gp mArg = cc->new_gp64();
    func->set_arg(2, mArg);
    for (std::unordered_map<std::string, int64_t>::iterator i = scope->varPositions.begin(); i != scope->varPositions.end(); i++) {
        lua_localSymbol *sym = &scope->symbols.at(i->first);
        x86::Gp arg = cc->new_gp64();
        if (offset < 2) {
            func->set_arg(i->second/8, arg);
            sym->located.first = arg;
			sym->cacheReg = UINT8_MAX;
        } else {
            x86::Mem stackMem;
            stackMem.set_base(mArg);
            stackMem.set_offset(sym->slot);
            sym->located.second = stackMem;
        }
        offset += 1;
    }
}

#include <deque>
#include "clobject.hpp"
StringLogger qlog0;

// 22 / NOVEMBER / 26 = Changed manual code to asmjit's compiler..

void *luaBundleFunction(std::vector<lua_biOpCode> *opcodes, lua_Scope *scope, bool _online_gen, void *F_MEM_UF, void *F_MEM_SCR, bool Script) {
    //Heart of this programming language
    dumpinf(opcodes);
    CL_ErrHandler m_clerrhandler;
    CodeHolder code;
    code.init(rt.environment(), rt.cpu_features());
    code.set_error_handler(&m_clerrhandler);
    x86::Compiler cc(&code);
    FuncNode *main;
    if (!_online_gen)
        main = cc.add_func(FuncSignature::build<uint64_t>());
    else
        main = cc.add_func(FuncSignature::build<uint64_t, uint64_t, uint64_t, uint64_t>());
    main->frame().set_indirect_branch_protection();
    main->frame().set_avx_enabled();
    a = &cc;
    if (_online_gen)
        _ASM__allocateArguments(&cc, scope, main);
    /*
    /// UNSUPPORTED BECAUSE OF COMPILER ///
    if (Script) {
        // Building a script
        
    } else {
        // Building a function
        if (!opcodes->at(opcodes->size()-2).nestedtoUpValues.empty()) {
            // Theres some locals that must be saved
            
        }
    }
    */
    x86::Gp virtualMemoryRegister;
    uint32_t size = opcodes->at(opcodes->size()-1).size;
    if (size > 0) {
        void *mem;
        Error err = asmjit::VirtMem::alloc(&mem, size, VirtMem::MemoryFlags::kAccessRW);
        virtualMemoryRegister = cc.new_gp64(); // Would not create any problem if size==0
        cc.mov(virtualMemoryRegister, Imm(mem));
    }
    qlog0.clear();
    code.set_logger(&qlog0);
    std::vector<_closure_helper> closures;
    Label end = cc.new_label();
    Label end_noXor = cc.new_label();
    lua_biOpCode *opcode = nullptr;
    lua_biOpCode *beforeOpcode = nullptr;
    uint64_t iterator = 0;
    lua_Scope *nowScope = scope;
    std::deque<std::pair<Label, Label>> scopeBlocks;
    x86::Gp toRet = x86::noReg;
    while (true) {
        try {
            opcode = &opcodes->at(iterator);
        } catch (std::out_of_range &e) {
            goto ENDSCRIPT;
        }
        /*
         * AND                              .
         * NOT                              .
         * OR                               .
         * VTN (Variable address)           .
         * IF                               .
         * ELSE                             .
         * ELSEIF                           .
         * SCOPE                            .
         * SCOPE_END                        .
         * FOR                              .
         * FOR EXPRESSION                   .
         * CALL <arguments>                 .
         * DECLARATION <to store addr>      .
         * FIRST LEXICAL OPCODES            .
         * SYNTAX SEPARATOR                 .
         * FUNCTION                         .
         * RAW LUA TO EVAL                  .
         * TABLE                            .
         * */
        switch (opcode->OPCODE) {
            case l_b_o_c_SCP: {
                // Scope change
                nowScope = opcode->SCOPE;
                break;
            }
            case l_b_o_c_DEC: {
                // Kinds of..
                // varAddress = contents
                // Get the varAddress
                x86::Gp varAddr = cc.new_gp64();
                Operand rVarAddr = _ASM__getPathToSelGp(&opcode->LLF, varAddr, nowScope, true);
                // Maybe it is a local, or either way it is a m_general variable (Must do not emerge both)
				// Check if it are a register (So if it are a general variable, modify it.)
				lua_localSymbol *sym = acquireVariableFromExtensionsPtr(std::string(opcode->LLF.at(0)._data.begin(), opcode->LLF.at(0)._data.end()), nowScope);
				if (sym->slot == 0 && rVarAddr.is_gp64()) {
					delete sym;
					x86::Mem X;
					X.set_base(rVarAddr.as<x86::Gp>());
					rVarAddr = X;
				}
                asmjit::Operand data = CLUA_EvalExprNReturn(&opcode->p.at(0), nowScope, {false, x86::noReg});
                // Keep it simple.
                if (!data.is_gp64() && !data.is_vec128()) {
                    x86::Gp gData = cc.new_gp64();
                    cc.emit(x86::Inst::kIdMov, gData, data);
                    data = gData;
                }
                cc.emit(data.is_vec128() ? x86::Inst::kIdMovq : x86::Inst::kIdMov, rVarAddr, data);
                break;
            }
            case l_b_o_c_IFS: {
                Label startPoint = cc.new_label();
                Label endPoint = cc.new_label();
                x86::Gp data = cc.new_gp64();
                asmjit::Operand rData = CLUA_EvalExprNReturn(&opcode->p.at(0), nowScope, {true, data});
                //if (!rData.is_gp64())
                //    cc.emit(rData.is_vec128() ? x86::Inst::kIdMovq : x86::Inst::kIdMov, data, rData);
                    
                cc.test(data, data);
                cc.jz(endPoint);
                cc.bind(startPoint);
                //
                scopeBlocks.push_back(std::pair<Label, Label>(startPoint, endPoint));
                closures.push_back(_closure_helper{x86::noReg, x86::noReg, x86::noReg, 1, 0, 0, nullptr});
                nowScope = opcode->SCOPE;
                break;
            }
            case l_b_o_c_FOR: {
                nowScope = opcode->SCOPE;
                uint8_t forType = _getForTypeExpression(&opcode->p);
                TString *vName = (TString*)opcode->ptr;
                switch (forType) {
                    case 0: {
                        m_LuaErrorHandler->reportError(_lua_es_InvalidUsage, 0, std::string("Internal error. Type for 'for' expression is 0"));
                        m_LuaErrorHandler->setFatal(true);
                        return nullptr;
                    }
                    case 1: {
                        // Numeric iterator
                        x86::Gp iterator = cc.new_gp64();
                        std::pair<Operand, bool> varD = _ASM__searchSymbolToUse(iterator, vName, nowScope, true);
                        if (varD.second) {
                            // Should crash
                            m_LuaErrorHandler->reportError(_lua_es_InvalidUsage, 0, std::string("Internal error. Variable 'local' for 'for' expression aren't local"));
                            m_LuaErrorHandler->setFatal(true);
                            return nullptr;
                        } else {
                            // varD.first should be a memory address or a live register (Teorically this is not possible)
                            x86::Mem slot;
                            x86::Gp varReg = cc.new_gp64();
                            lua_localSymbol *sym = acquireVariableFromExtensionsPtr(vName, nowScope);
                            if (sym) {
                                slot.set_base(virtualMemoryRegister);
                                slot.set_offset(sym->slot);
                                iterator = varReg;
                                sym->located.first = iterator;
                                sym->located.second = slot;
                            } else {
                                m_LuaErrorHandler->reportError(_lua_es_InvalidUsage, 0, std::string("Internal error. Variable slot are nullptr for 'for' expression"));
                                m_LuaErrorHandler->setFatal(true);
                                return nullptr;
                            }
                        }
                        // Now..
                        x86::Gp *startPointReg = nullptr;     // i = <1>, 1, 1
                        x86::Gp *stepReg = nullptr;           // i = 1, 1, <1>
                        x86::Gp *reachedPointReg = nullptr;   // i = 1, <1>, 1
                        int64_t imm_startPointReg = 0;
                        int64_t imm_stepReg = 0;
                        int64_t imm_reachedPointReg = 0;
                        bool skipped_vName = false;
                        std::pair<bool, Operand> statusPerFrame;
                        for (std::vector<LuaLexFrame> &framevec: opcode->p) {
                            for (LuaLexFrame &frame: framevec) {
                                switch (frame.key) {
                                    case _L_PATH: {
                                        if (!skipped_vName) {
                                            skipped_vName = !skipped_vName;
                                            continue;
                                        }
                                        x86::Gp pathWay;
                                        
                                        statusPerFrame = {true, pathWay};
                                        goto DEFAULT;
                                    }
                                    case _L_NUMBER: {
                                        statusPerFrame = {false, Imm(std::stoll(std::string(frame._data.begin(), frame._data.end())))};
                                    }
                                    default: {
                                        if (statusPerFrame.second.op_type() == OperandType(0)) {
                                            continue; // Should exit but i'm lazy
                                        }
                                        DEFAULT:
                                        x86::Gp *selectedGp = startPointReg == nullptr ? startPointReg : (reachedPointReg == nullptr ? reachedPointReg : stepReg);
                                        int64_t *imm = imm_startPointReg == 0 ? &imm_startPointReg : (imm_reachedPointReg == 0 ? &imm_reachedPointReg : &imm_stepReg);
                                        if (selectedGp != nullptr || *imm != 0) {
                                            // Everything was allocated..
                                            goto finishedLine;
                                        }
                                        if (statusPerFrame.second.is_gp64()) {
                                            // Maybe use them instead rather than alloc a new gp..
                                            if (!startPointReg) {
                                                // Cannot cast directly!
                                                cc.xor_(iterator, iterator);
                                                cc.mov(iterator, statusPerFrame.second.as<x86::Gp>());
                                                startPointReg = new x86::Gp(); // Leave empty
                                            } else
                                                selectedGp = new x86::Gp(statusPerFrame.second.as<x86::Gp>());
                                        } else {
                                            // Maybe a imm or a vector
                                            if (statusPerFrame.second.is_imm()) {
                                                // Kind: can be saved as IMM
                                                *imm = statusPerFrame.second.as<Imm>().value();
                                            } else {
                                                if (statusPerFrame.second.is_vec128()) {
                                                    // Kind: can be saved as IMM
                                                    x86::Gp Gp = startPointReg == nullptr ? iterator : cc.new_gp64();
                                                    cc.cvtsd2si(Gp, statusPerFrame.second.as<x86::Vec>());
                                                    selectedGp = new x86::Gp(Gp);
                                                } else if (statusPerFrame.second.is_mem()) {
                                                    if (!startPointReg) {
                                                        cc.mov(iterator, statusPerFrame.second.as<x86::Mem>());
                                                    } else {
                                                        x86::Gp Gp = cc.new_gp64();
                                                        cc.mov(Gp, statusPerFrame.second.as<x86::Mem>());
                                                        selectedGp = new x86::Gp(Gp);
                                                    }
                                                }/* else { // Some special lexical keys should be somewhere, so this could throw this error if a special key are found
                                                    m_LuaErrorHandler->reportError(_lua_es_InvalidUsage, 0, std::string("Internal error. Other type for number iterator found, which is unsupported!"));
                                                    m_LuaErrorHandler->setFatal(true);
                                                    _ASM__doCrash(_lua_es_UnknownDataIdx); // Emit core dump
                                                }*/
                                            }
                                        }
                                        statusPerFrame = {false, Operand()};
                                        break;
                                    }
                                }
                            }
                        }
                        finishedLine:
                        if (imm_startPointReg > 0) {
                            cc.mov(iterator, imm_startPointReg);
                        }
                        closures.push_back(_closure_helper{iterator, reachedPointReg ? *reachedPointReg : x86::noReg, stepReg ? *stepReg : x86::noReg, 2, imm_reachedPointReg, imm_stepReg, vName, 0});
                        Label startPoint = cc.new_label();
                        Label endPoint = cc.new_label();
                        cc.bind(startPoint);
                        scopeBlocks.push_back({startPoint, endPoint});
                        if (reachedPointReg)
                            delete reachedPointReg;
                        if (stepReg)
                            delete stepReg;
                        break;
                    }
                    case 2: {
                        // [ for a, b in X ] do
                        break;
                    }
                }
                break;
            }
            case l_b_o_c_ELI: {
                break;
            }
            case l_b_o_c_ELS: {
                Label startPoint = cc.new_label();
                Label endPoint = cc.new_label();
                cc.jmp(startPoint);
                cc.bind(scopeBlocks.back().second); // Bind the endPoint of the latest 'if' block
                scopeBlocks.pop_back();
                scopeBlocks.push_back({startPoint, endPoint});
                break;
            }
            case l_b_o_c_SCE: {
                if (closures.empty()) {
                    m_LuaErrorHandler->reportError(_lua_es_InvalidUsage, 0, std::string("Typing error. done/end keywords used without a code block start"));
                    m_LuaErrorHandler->setFatal(true);
                    _ASM__doCrash(_lua_es_BadTyping);
                }
                switch (closures.back().closureType) {
                    case 2: {
                        Label notDone = scopeBlocks.back().first;
                        Label done = scopeBlocks.back().second;
                        x86::Gp mainGp = closures.back().mainReg;
                        int64_t imm_STEP = closures.back().step_;
                        int64_t imm_REAC = closures.back().toCmp_;
                        
                        // If using reachedPoint higher than imm32 value, then use a new register..
                        Operand secEmitOp;
                        if (static_cast<uint64_t>(imm_REAC) <= UINT32_MAX && imm_REAC != 0) {
                            secEmitOp = Imm(static_cast<int32_t>(imm_REAC));
                        } else {
                            if (imm_REAC != 0) {
                                x86::Gp toCmp = cc.new_gp64();
                                cc.mov(toCmp, imm_REAC);
                                secEmitOp = toCmp;
                            } else {
                                secEmitOp = closures.back().cmpReg;
                            }
                        }
                        cc.emit(x86::Inst::kIdCmp, mainGp, secEmitOp);
                        cc.jge(done);
                        Operand stepAdd = imm_STEP > 0 ? Operand(Imm(imm_STEP)) : Operand(closures.back().stepReg);
                        if (stepAdd.is_imm() || (stepAdd.id() != x86::noReg.id())) {
                            if (stepAdd.is_imm()) {
                                if (stepAdd.as<Imm>().value() > UINT32_MAX) {
                                    x86::Gp nGp = cc.new_gp64();
                                    cc.mov(nGp, stepAdd.as<Imm>());
                                    stepAdd = nGp;
                                }
                            }
                            cc.emit(x86::Inst::kIdAdd, mainGp, stepAdd);
                        } else {
                            cc.inc(mainGp);
                        }
                        cc.jmp(notDone);
                        cc.bind(done);
                        // mainGp should be saved
                        lua_localSymbol *sym = acquireVariableFromExtensionsPtr(closures.back()._vName, nowScope);
                        cc.mov(sym->located.second, mainGp);
                        sym->located.first = x86::noReg;
                        goto noBind;
                    }
                }
                cc.bind(scopeBlocks.back().second);
                noBind:
                closures.pop_back();
                scopeBlocks.pop_back();
				if (nowScope->saveVarsACT) {
					for (std::set<std::string>::iterator i = nowScope->saveVars.begin(); i != nowScope->saveVars.end(); i++) {
						std::string varName = *i;
						lua_localSymbol *sym = acquireVariableFromExtensionsPtr(*i, nowScope);
						cc.emit(x86::Inst::kIdMov, sym->located.second, sym->located.first);
						sym->located.first = x86::noReg;
					}
				}
                nowScope = nowScope->rSCOPE;
                break;
            }
            case l_b_o_c_STO: {
                x86::Gp data = cc.new_gp64();
                asmjit::Operand rData = CLUA_EvalExprNReturn(&opcode->p.at(0), nowScope, {false, x86::noReg}, false);
                // May need to allocate a new space for the local variable..
                x86::Mem slot;
                slot.set_base(virtualMemoryRegister);
                slot.set_offset(opcode->toMemOffset);
				if (rData.is_imm() && rData.as<Imm>().value() > PTRMASK) {
					x86::Gp toM = cc.new_gp64();
					cc.emit(x86::Inst::kIdMov, toM, rData);
					rData = toM;
				}
                cc.emit(x86::Inst::kIdMov, slot, rData);
                // Save
                lua_localSymbol *sym = acquireVariableFromExtensionsPtr(*(std::string*)opcode->ptr, nowScope);
                sym->located.second = slot;
				// sym->located.first = XX // TODO: Sync this key.
                break;
            }
            case l_b_o_c_FUN: {
                // Build function
                x86::Gp r0 = cc.new_gp64();
                x86::Gp r1 = cc.new_gp64();
                x86::Gp r2 = cc.new_gp64();
                x86::Gp ret = cc.new_gp64();
                cc.mov(r0, opcode->FuncPTR2);
                cc.mov(r1, opcode->SCOPE);
                cc.mov(r2, true);
                InvokeNode *bundleFunc;
                cc.invoke(Out(bundleFunc), Imm(luaBundleFunction), FuncSignature::build<uint64_t, uint64_t, uint64_t, uint64_t>());
                bundleFunc->set_arg(0, r0);
                bundleFunc->set_arg(1, r1);
                bundleFunc->set_arg(2, r2);
                bundleFunc->set_ret(0, ret);
				Operand path = opcode->_F_LOCAL ? x86::Mem() : _ASM__getPathToSelGp(opcode->path->getData(), r0, nowScope, true);
				if (opcode->_F_LOCAL) {
					x86::Mem slot;
					slot.set_base(virtualMemoryRegister);
					slot.set_offset(opcode->toMemOffset);
					path = slot;
					lua_localSymbol *sym = acquireVariableFromExtensionsPtr(opcode->path->getHeaderVarString(), nowScope);
					sym->located.second = slot;
					sym->located.first = ret; // Do not waste instructions.
				}
                cc.emit(x86::Inst::kIdMov, path, ret);
                break;
            }
            case l_b_o_c_CFN: {
                // Call function
                std::vector<x86::Gp> args;
                if (opcode->fixedaddr) {
                    _ASM__constructArgsCall(&opcode->p, &args, nowScope);
                    InvokeNode *node;
                    cc.invoke(Out(node), Imm(lua_getPtr(*(uint64_t*)opcode->fixedaddr)), FuncSignature::build<uint64_t, uint64_t, uint64_t, uint64_t>());
                    _ASM__bindArguments(args, node);
                } else {
                    if (opcode->ptr) {
                        // Object call
                        std::string objectName = *(std::string*)opcode->ptr;
                        if (ObjectFuncIds.find(objectName) == ObjectFuncIds.end()) {
                            m_LuaErrorHandler->reportError(_lua_es_UnknownErr, 0, ("Invalid object name: "+objectName).c_str());
                            m_LuaErrorHandler->reportWarning(_lua_es_UnknownDataIdx, 0, "Skipping object execution.");
                            _ASM__doCrash(_lua_es_BadTyping);
                        } else {
                            auto *functions = &ObjectFuncIds.at(objectName);
                            LuaLexFrame *frame = &opcode->LLF.at(0);
                            if (frame->key == _L_PATH) {
                                if (frame->addr->needToResolveAddr()) {
                                    m_LuaErrorHandler->reportWarning(_lua_es_UnknownDataIdx, 0, "Needed to resolve address, but object execution denied.");
                                    _ASM__doCrash(_lua_es_InvalidUsage);
                                    break;
                                }
                                uint64_t fAddr = 0;
                                std::string fName = std::string(opcode->LLF.at(0).addr->getBack()->_data.begin(), opcode->LLF.at(0).addr->getBack()->_data.end());
                                try {
                                    fAddr = functions->at(fName);
                                } catch (std::out_of_range &e) {
                                    m_LuaErrorHandler->reportWarning(_lua_es_NonFunction, 0, "Object's required function doesn't exist!");
                                    _ASM__doCrash(_lua_es_UnknownDataIdx);
                                    break;
                                }
                                LuaLexFrame SELF(_L_PATH);
                                lua_AddrPath *path = new lua_AddrPath();
                                path->assignNewAddr(std::vector<LuaLexFrame>{*opcode->LLF.at(0).addr->getBack()});
                                path->getBack()->_LK = true;
                                lua_Expression argsU = _CPP__insertToFirstPosition(std::vector<LuaLexFrame>{SELF}, &opcode->p);
                                _ASM__constructArgsCall(&argsU, &args, nowScope);
                                InvokeNode *oNode;
                                cc.invoke(Out(oNode), Imm(fAddr), FuncSignature::build<uint64_t, uint64_t, uint64_t, uint64_t>());
                                _ASM__bindArguments(args, oNode);
                            } else {
                                m_LuaErrorHandler->reportError(_lua_es_UnknownErr, 0, "During object compile time: Not PATH frame");
                                m_LuaErrorHandler->reportWarning(_lua_es_UnknownDataIdx, 0, "Skipping object execution.");
                                _ASM__doCrash(_lua_es_BadTyping);
                            }
                        }
                    } else {
                        // Normal calls...
                        x86::Gp addr = cc.new_gp64();
                        asmjit::Operand rAddr = CLUA_EvalExprNReturn(&opcode->LLF, nowScope, {false, addr});
                        _ASM__constructArgsCall(&opcode->p, &args, nowScope);
                        InvokeNode *node;
						lua_localSymbol *sym = acquireVariableFromExtensionsPtr(std::string(opcode->LLF.at(0)._data.begin(), opcode->LLF.at(0)._data.end()), nowScope);
						if (sym->qID == 3) {
							// Transform rAddr to be a register.
							cc.emit(x86::Inst::kIdMov, addr, rAddr);
							rAddr = addr;
							a->shl(rAddr.as<x86::Gp>(), 16);
							a->shr(rAddr.as<x86::Gp>(), 16);
							delete sym; // new lua_localSymbol
						} else {
							// rAddr is already a Register
						}
                        cc.invoke(Out(node), rAddr.as<x86::Gp>(), FuncSignature::build<uint64_t, uint64_t, uint64_t, uint64_t>());
                        _ASM__bindArguments(args, node);
                    }
                }
                break;
            }
            case l_b_o_c_RET: {
                if (opcode->ATR) {
                    toRet = cc.new_gp64();
                    CLUA_EvalExprNReturn(&opcode->LLF, nowScope, {true, toRet}, false);
                    cc.jmp(end_noXor);
                } else {
                    cc.jmp(end);
                }
                break;
            }
            case l_b_o_c_NOP: {
                cc.nop();
                break;
            }
            default: {
                // Not handled..
            }
        }
        iterator++;
        beforeOpcode = opcode;
    }
    ENDSCRIPT:
    
    cc.bind(end);
    x86::Gp retGp = toRet != x86::noReg ? toRet : cc.new_gp64();
    cc.xor_(retGp, retGp);
    toRet = toRet == x86::noReg ? retGp : toRet;
    cc.bind(end_noXor);
    cc.ret(toRet);
    
    cc.finalize();
    
    std::cout << "\033[1;33mAssembly Code:\033[0m \n" << qlog0.data() << "\n\033[1;33mSize: " << code.code_size() << "\033[0m" << std::endl;
    void *toalloc = nullptr;
    Error ERR = rt.add(&toalloc, &code);
    if (ERR != Error::kOk) {
        return nullptr;
    }
    return toalloc;
}













































