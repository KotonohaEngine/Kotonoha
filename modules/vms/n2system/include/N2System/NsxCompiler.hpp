// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
#include <N2System/NsxGlobals.hpp>
#include <N2System/NsxSymbols.hpp>
#include <cctype>
#include <cmath>
#include <cstring>
#include <locale>
#include <sstream>
#include <unordered_map>

namespace N2System {
namespace nsx_compile_detail {
enum class Kind { End, Word, Variable, Flag, String, Number, Symbol };
struct Token { Kind kind; std::string text; std::size_t begin,end; };
inline bool word(unsigned char c) {
  return std::isalnum(c) || c=='_' || c>=128;
}
inline std::vector<Token> lex(std::string_view source) {
  std::vector<Token> tokens;
  std::size_t p=source.substr(0,3)=="\xef\xbb\xbf"?3:0;
  bool lineStart=true;
  auto quoted=[&](char quote) {
    std::string out;
    ++p;
    while(p<source.size()) {
      char c=source[p++];
      if(c==quote) return out;
      if(c=='\\'&&p<source.size()) {
        char q=source[p++];
        if(q=='n') c='\n'; else if(q=='r') c='\r'; else if(q=='t') c='\t';
        else if(q==quote||q=='\\') c=q;
        else {out.push_back('\\'); c=q;}
      }
      out.push_back(c);
    }
    throw std::runtime_error("unterminated NSS quoted token");
  };
  while(p<source.size()) {
    const char c=source[p];
    if(std::isspace(static_cast<unsigned char>(c))) {
      if(c=='\n'||c=='\r') lineStart=true;
      ++p; continue;
    }
    if(source.substr(p,2)=="//"||(lineStart&&c=='.'&&
       (p+1==source.size()||!std::isdigit(static_cast<unsigned char>(source[p+1]))))) {
      const auto e=source.find_first_of("\r\n",p); p=e==std::string_view::npos?source.size():e; continue;
    }
    if(source.substr(p,2)=="/*") {
      const auto e=source.find("*/",p+2);
      if(e==std::string_view::npos) throw std::runtime_error("unterminated NSS comment");
      p=e+2; continue;
    }
    lineStart=false;
    const auto start=p;
    Kind kind=Kind::Symbol;
    std::string text;
    if(c=='$'||c=='#') {
      kind=c=='$'?Kind::Variable:Kind::Flag; ++p;
      if(p<source.size()&&(source[p]=='"'||source[p]=='\'')) text=quoted(source[p]);
      else {
        const auto b=p; while(p<source.size()&&word(source[p])) ++p;
        text=std::string(source.substr(b,p-b));
      }
      if(text.empty()) throw std::runtime_error("empty NSS variable name");
    } else if(c=='"'||c=='\'') {
      kind=Kind::String; text=quoted(c);
    } else if(std::isdigit(static_cast<unsigned char>(c))||
              (c=='.'&&p+1<source.size()&&std::isdigit(static_cast<unsigned char>(source[p+1])))) {
      kind=Kind::Number; ++p;
      while(p<source.size()&&(std::isdigit(static_cast<unsigned char>(source[p]))||
            source[p]=='.'||source[p]=='e'||source[p]=='E'||
            ((source[p]=='+'||source[p]=='-')&&(source[p-1]=='e'||source[p-1]=='E')))) ++p;
      text=std::string(source.substr(start,p-start));
    } else if(word(c)) {
      kind=Kind::Word; ++p; while(p<source.size()&&word(source[p])) ++p;
      text=std::string(source.substr(start,p-start));
    } else {
      const auto two=source.substr(p,2);
      if(two=="=="||two=="!="||two=="<="||two==">="||two=="&&"||two=="||"||
         two=="+="||two=="-="||two=="*="||two=="/="||two=="++"||two=="--") p+=2;
      else ++p;
      text=std::string(source.substr(start,p-start));
    }
    tokens.push_back({kind,std::move(text),start,p});
    if(tokens.size()>200000) throw std::runtime_error("NSS token limit");
  }
  tokens.push_back({Kind::End,{},source.size(),source.size()});
  return tokens;
}
struct Expr {
  enum class Type { Atom, Unary, Binary, Assign, Call };
  Type type=Type::Atom;
  Token token;
  std::vector<Expr> args;
};
struct Statement {
  enum class Type { Block, Expression, If, While, Break, Continue, Return, Select, Case, Label };
  Type type=Type::Block;
  std::size_t begin=0,end=0;
  std::string name;
  std::optional<Expr> expression;
  std::vector<Statement> children;
};
struct Routine {
  NsxSubroutineKind kind;
  std::string name;
  std::vector<std::string> params;
  Statement body;
};
inline int precedence(std::string_view op) {
  if(op=="="||op=="+="||op=="-="||op=="*="||op=="/="||op=="++"||op=="--") return 1;
  if(op=="&&"||op=="||") return 2;
  if(op=="=="||op=="!=") return 3;
  if(op=="<"||op==">"||op=="<="||op==">=") return 4;
  if(op=="+"||op=="-") return 5;
  if(op=="*"||op=="/"||op=="%") return 6;
  return 0;
}
class Parser {
  std::vector<Token> tokens_;
  std::size_t p_=0;
  unsigned depth_=0;
  struct Depth {
    unsigned &n;
    explicit Depth(unsigned &v):n(v){if(++n>128)throw std::runtime_error("NSS nesting limit");}
    ~Depth(){--n;}
  };
  const Token &peek() const {return tokens_[p_];}
  Token pop(){if(peek().kind==Kind::End)fail("unexpected end of NSS");return tokens_[p_++];}
  bool at(std::string_view s) const {return (peek().kind==Kind::Symbol||peek().kind==Kind::Word)&&peek().text==s;}
  bool take(std::string_view s){if(!at(s))return false;++p_;return true;}
  void expect(std::string_view s){if(!take(s))fail("expected '"+std::string(s)+"'");}
  [[noreturn]] void fail(std::string msg) const {
    throw std::runtime_error("NSS byte "+std::to_string(peek().begin)+": "+msg);
  }
  std::string name() {
    auto t=pop();
    if(t.kind!=Kind::Word&&t.kind!=Kind::String&&t.kind!=Kind::Variable)fail("expected name");
    return t.text;
  }
  void terminator(){if(!take(";")&&!take(":"))fail("missing statement terminator");while(take(";")||take(":")){}}
  Expr expression(int min=1) {
    Depth guard(depth_);
    Expr left;
    if(at("!")||at("+")||at("-")||at("@")) {
      left.type=Expr::Type::Unary;left.token=pop();left.args.push_back(expression(7));
    } else if(take("(")) {left=expression();expect(")");}
    else {
      left.token=pop();
      if(left.token.kind==Kind::Symbol)fail("expected expression");
      if(left.token.kind==Kind::Word&&take("(")) {
        left.type=Expr::Type::Call;
        if(!take(")")) {
          do {left.args.push_back(expression());}while(take(","));
          expect(")");
        }
      }
    }
    while(peek().kind==Kind::Symbol) {
      const int prec=precedence(peek().text);
      if(prec<min||prec==0)break;
      Expr result;result.token=pop();
      result.type=prec==1?Expr::Type::Assign:Expr::Type::Binary;
      result.args.push_back(std::move(left));
      // Rebuild's parser uses the same precedence for its RHS recursion.
      if(result.token.text!="++"&&result.token.text!="--")
        result.args.push_back(expression(prec));
      left=std::move(result);
    }
    return left;
  }
  Statement statement() {
    Depth guard(depth_);
    Statement s;s.begin=peek().begin;
    if(take("{")) {
      while(!take("}")) {
        if(peek().kind==Kind::End)fail("unclosed block");
        if(take(";"))continue;
        s.children.push_back(statement());
      }
    } else if(take("if")) {
      s.type=Statement::Type::If;expect("(");s.expression=expression();expect(")");
      s.children.push_back(statement());if(take("else"))s.children.push_back(statement());
    } else if(take("while")) {
      s.type=Statement::Type::While;expect("(");s.expression=expression();expect(")");
      s.children.push_back(statement());
    } else if(take("break")) {s.type=Statement::Type::Break;terminator();}
    else if(take("continue")) {s.type=Statement::Type::Continue;terminator();}
    else if(take("return")) {s.type=Statement::Type::Return;terminator();}
    else if(take("select")) {
      s.type=Statement::Type::Select;expect("{");
      while(!take("}")) {
        Statement c;c.type=Statement::Type::Case;c.begin=peek().begin;
        expect("case");c.name=name();(void)take(":");c.children.push_back(statement());
        c.end=tokens_[p_-1].end;s.children.push_back(std::move(c));
      }
    } else if(peek().kind==Kind::Word&&tokens_[p_+1].text==":") {
      s.type=Statement::Type::Label;s.name=pop().text;expect(":");
      s.children.push_back(statement());
    } else {
      s.type=Statement::Type::Expression;
      s.expression=expression();
      // A no-argument invocation without parentheses is accepted by NSS.
      if(s.expression->type==Expr::Type::Atom&&s.expression->token.kind==Kind::Word)
        s.expression->type=Expr::Type::Call;
      terminator();
    }
    s.end=tokens_[p_-1].end;return s;
  }
public:
  explicit Parser(std::string_view source):tokens_(lex(source)){}
  std::vector<Routine> parse() {
    std::vector<Routine> out;
    while(peek().kind!=Kind::End) {
      Routine r;
      if(take("chapter"))r.kind=NsxSubroutineKind::Chapter;
      else if(take("scene"))r.kind=NsxSubroutineKind::Scene;
      else if(take("function"))r.kind=NsxSubroutineKind::Function;
      else fail("expected declaration");
      r.name=name();
      if(r.kind==NsxSubroutineKind::Function) {
        expect("(");
        if(!take(")")) {do{r.params.push_back(name());}while(take(","));expect(")");}
      }
      if(!at("{"))fail("expected declaration body");
      r.body=statement();out.push_back(std::move(r));
    }
    return out;
  }
};
class Emitter {
  NsxModule module_;
  NsxGlobals &globals_;
  const std::vector<Routine> &routines_;
  std::unordered_map<std::string,uint16_t> functions_, strings_, varTokens_,flagTokens_;
  std::vector<uint8_t> *code_=nullptr;
  std::size_t codeBase_=0;
  std::unordered_set<std::string> parameters_;
  struct Loop {std::optional<std::size_t> start;std::vector<std::size_t> breaks;};
  std::vector<Loop> loops_;
  unsigned exprDepth_=0;
  void byte(uint8_t b){code_->push_back(b);}
  void word16(uint16_t v){byte(static_cast<uint8_t>(v));byte(static_cast<uint8_t>(v>>8));}
  void op16(uint8_t op,uint16_t value){byte(op);word16(value);}
  std::size_t pos() const{return code_->size();}
  std::size_t jump(uint8_t op){auto at=pos();op16(op,0);return at;}
  void patch(std::size_t at,std::size_t dest) {
    const auto offset=int64_t(dest)-int64_t(at);
    nsx_detail::check(offset>=-32768&&offset<=32767,"NSS branch exceeds NSX range");
    const auto raw=static_cast<uint16_t>(offset);
    (*code_)[at+1]=static_cast<uint8_t>(raw);(*code_)[at+2]=static_cast<uint8_t>(raw>>8);
  }
  uint16_t slot(const std::string &name,bool flag) {
    auto &map=flag?flagTokens_:varTokens_;
    if(auto it=map.find(name);it!=map.end())return it->second;
    auto &names=flag?globals_.flags:globals_.variables;
    auto &system=flag?globals_.systemFlags:globals_.systemVariables;
    nsx_detail::check(names.size()<0xffffu,"NSX global slot limit");
    const auto token=static_cast<uint16_t>(names.size());
    names.push_back(name);map.emplace(name,token);
    if(name.compare(0,6,"SYSTEM")==0)system.push_back(token);
    return token;
  }
  uint16_t string(const std::string &s) {
    if(auto it=strings_.find(s);it!=strings_.end())return it->second;
    nsx_detail::check(module_.strings.size()<0xffffu,"NSX string token limit");
    auto token=static_cast<uint16_t>(module_.strings.size());
    module_.strings.push_back(s);strings_.emplace(s,token);return token;
  }
  void numeric(float n) {
    if(n==0){byte(0x10);return;}if(n==1){byte(0x11);return;}
    byte(0x16);byte(2);uint32_t bits;std::memcpy(&bits,&n,sizeof(bits));
    for(unsigned i=0;i<4;++i)byte(static_cast<uint8_t>(bits>>(8*i)));
  }
  void literal(const std::string &s,bool constant) {
    if(constant)if(auto id=nsxConstantId(s)){byte(0x16);byte(6);byte(*id);return;}
    if(s.empty())byte(0x15);else{byte(0x16);byte(5);word16(string(s));}
  }
  static uint8_t binaryId(std::string_view op) {
    constexpr std::string_view ops[]={"*","/","%","+","-","==","!=","<=",">=","<",">","&&","||"};
    for(uint8_t i=0;i<13;++i)if(ops[i]==op)return i;
    throw std::runtime_error("unknown NSS binary operator");
  }
  void binary(std::string_view op) {
    const auto id=binaryId(op);
    if(id==5||id==6)byte(id==5?0x20:0x21);else{byte(0x22);byte(id);}
  }
  void expr(const Expr &e,bool constants=true) {
    // AST recursion is bounded by the parser; emission also bounds long chains.
    if(++exprDepth_>128)throw std::runtime_error("NSS expression depth limit");
    const auto &t=e.token;
    switch(e.type) {
    case Expr::Type::Atom:
      if(t.kind==Kind::Number) {
        std::istringstream in(t.text);in.imbue(std::locale::classic());float n;
        if(!(in>>n)||in.peek()!=std::char_traits<char>::eof()||!std::isfinite(n))
          throw std::runtime_error("invalid NSS numeric literal");
        numeric(n);
      } else if(t.kind==Kind::Variable||t.kind==Kind::Flag||
                (t.kind==Kind::Word&&(parameters_.count(t.text)||varTokens_.count(t.text)))) {
        const bool flag=t.kind==Kind::Flag;op16(flag?0x18:0x17,slot(t.text,flag));
      } else if(t.kind==Kind::Word&&nsxNameEqual(t.text,"true"))byte(0x12);
      else if(t.kind==Kind::Word&&nsxNameEqual(t.text,"false"))byte(0x13);
      else if(t.kind==Kind::Word&&nsxNameEqual(t.text,"null"))byte(0x14);
      else literal(t.text,constants);
      break;
    case Expr::Type::Unary:
      expr(e.args[0],constants);
      if(t.text=="-")byte(0x1d);else if(t.text=="!")byte(0x1e);else if(t.text=="@")byte(0x1f);
      break;
    case Expr::Type::Binary:
      expr(e.args[1],constants);expr(e.args[0],constants);binary(t.text);break;
    case Expr::Type::Assign: {
      const auto &target=e.args[0];
      const auto &v=target.token;
      nsx_detail::check(target.type==Expr::Type::Atom&&
          (v.kind==Kind::Variable||v.kind==Kind::Flag||
           (v.kind==Kind::Word&&(parameters_.count(v.text)||varTokens_.count(v.text)))),
          "invalid NSS assignment target");
      const bool flag=v.kind==Kind::Flag;
      const auto token=slot(v.text,flag);
      if(t.text=="++"||t.text=="--") {op16(flag?0x18:0x17,token);byte(t.text=="++"?0x1b:0x1c);}
      else {
        expr(e.args[1],constants);
        if(t.text!="="){op16(flag?0x18:0x17,token);binary(std::string_view(t.text).substr(0,1));}
      }
      op16(flag?0x1a:0x19,token);byte(0x14);break;
    }
    case Expr::Type::Call:
      if(auto id=nsxBuiltinId(t.text)) {
        nsx_detail::check(e.args.size()<=255,"NSX builtin argument limit");
        for(std::size_t i=0;i<e.args.size();++i)expr(e.args[i],i!=0);
        byte(0x33);byte(*id);byte(static_cast<uint8_t>(e.args.size()));
      } else {
        const auto it=functions_.find(t.text);
        nsx_detail::check(it!=functions_.end(),"unresolved NSS function");
        const auto &params=routines_[it->second].params;
        nsx_detail::check(e.args.size()<=params.size(),"too many NSS function arguments");
        for(std::size_t i=0;i<e.args.size();++i){expr(e.args[i],false);op16(0x19,slot(params[i],false));}
        op16(0x34,it->second);byte(0x14);
      }
      break;
    }
    --exprDepth_;
  }
  void statement(const Statement &s) {
    const auto start=pos();
    using T=Statement::Type;
    switch(s.type) {
    case T::Block:case T::Label:for(const auto &c:s.children)statement(c);break;
    case T::Expression:expr(*s.expression);byte(0x23);break;
    case T::If: {
      expr(*s.expression);auto no=jump(0x32);statement(s.children[0]);
      if(s.children.size()==2){auto done=jump(0x30);patch(no,pos());statement(s.children[1]);patch(done,pos());}
      else { patch(no,pos()); }
      break;
    }
    case T::While: {
      auto loop=pos();expr(*s.expression);auto done=jump(0x32);
      loops_.push_back({loop,{}});statement(s.children[0]);patch(jump(0x30),loop);
      patch(done,pos());for(auto b:loops_.back().breaks)patch(b,pos());loops_.pop_back();break;
    }
    case T::Break:
      nsx_detail::check(!loops_.empty(),"break outside NSS loop");loops_.back().breaks.push_back(jump(0x30));break;
    case T::Continue:
      nsx_detail::check(!loops_.empty()&&loops_.back().start.has_value(),"continue outside NSS while");
      patch(jump(0x30),*loops_.back().start);break;
    case T::Return:byte(0x38);break;
    case T::Select: {
      auto loop=pos();byte(0x40);loops_.push_back({std::nullopt,{}});
      for(const auto &c:s.children)statement(c);
      byte(0x42);patch(jump(0x32),loop);
      for(auto b:loops_.back().breaks)patch(b,pos());
      loops_.pop_back();byte(0x43);break;
    }
    case T::Case: {
      op16(0x41,string(s.name));auto no=jump(0x32);
      statement(s.children[0]);patch(no,pos());break;
    }
    }
    if(pos()>start) {
      nsx_detail::check(module_.sourceMappings.size()<0xffffu,"NSX debug mapping limit");
      module_.sourceMappings.push_back({static_cast<uint32_t>(s.begin),
        static_cast<uint32_t>(s.end-s.begin),static_cast<uint32_t>(codeBase_+start),
        static_cast<uint32_t>(pos()-start)});
    }
  }
public:
  Emitter(std::string name,NsxGlobals &globals,const std::vector<Routine> &routines)
      :globals_(globals),routines_(routines) {
    module_.name=std::move(name);
    for(std::size_t i=0;i<globals_.variables.size();++i)varTokens_[globals_.variables[i]]=static_cast<uint16_t>(i);
    for(std::size_t i=0;i<globals_.flags.size();++i)flagTokens_[globals_.flags[i]]=static_cast<uint16_t>(i);
  }
  NsxModule emit() {
    std::unordered_set<std::string> names;
    nsx_detail::check(routines_.size()<=0xffffu,"NSX subroutine limit");
    for(std::size_t i=0;i<routines_.size();++i) {
      const auto &r=routines_[i];
      nsx_detail::check(names.insert(r.name).second,"duplicate NSS subroutine");
      if(r.kind==NsxSubroutineKind::Function)functions_.emplace(r.name,static_cast<uint16_t>(i));
    }
    std::size_t offset=0;
    for(const auto &r:routines_) {
      NsxSubroutine s;s.kind=r.kind;s.name=r.name;s.parameters=r.params;
      parameters_.clear();for(const auto &p:r.params)parameters_.insert(p);
      code_=&s.code;codeBase_=offset+4;s.bytecodeStart=static_cast<uint32_t>(codeBase_);
      statement(r.body);byte(0x38);
      nsx_detail::check(s.code.size()+2<=0xffffu,"NSX subroutine too large");
      offset=codeBase_+s.code.size();module_.subroutines.push_back(std::move(s));
    }
    return std::move(module_);
  }
};
} // namespace nsx_compile_detail

// Compile the supported NSS grammar into real NSX instructions. The caller
// keeps a shared globals table across modules. On error it is unchanged.
// Imports, embedded PRE code, curve syntax and title-specific lexical quirks
// are rejected rather than silently lowered to no-ops.
inline std::optional<NsxModule> compileNsx(std::string_view source,std::string name,
                                          NsxGlobals &globals,std::string &error) {
  error.clear();
  try {
    nsx_detail::check(source.size()<=4u*1024u*1024u,"NSS source size limit");
    auto routines=nsx_compile_detail::Parser(source).parse();
    std::stable_sort(routines.begin(),routines.end(),[](const auto &a,const auto &b){return a.kind<b.kind;});
    auto staged=globals;
    auto module=nsx_compile_detail::Emitter(std::move(name),staged,routines).emit();
    globals=std::move(staged);
    return module;
  } catch(const std::exception &e) {error=e.what();return std::nullopt;}
}
} // namespace N2System
