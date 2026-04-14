#include "my_semantic.h"
#include <algorithm>

using std::string;

namespace {
bool ends_with(const string &s, const string &suffix) {
  if (s.size() < suffix.size())
    return false;
  return s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}
} // namespace

void SemanticAnalyzer::set_error(const string &msg) {
  if (last_error.empty())
    last_error = msg;
}

bool SemanticAnalyzer::analyze(const ASTNode *root) {
  last_error.clear();
  scopes.clear();
  functions.clear();
  current_return_type.clear();
  loop_depth = 0;

  if (!root) {
    set_error("empty AST");
    return false;
  }
  scopes.push_back({});
  if (!collect_program(root))
    return false;
  return analyze_program(root);
}

bool SemanticAnalyzer::collect_program(const ASTNode *root) {
  if (root->kind != "Program") {
    set_error("expected Program root");
    return false;
  }
  for (const auto &child_ptr : root->children) {
    const ASTNode *child = child_ptr.get();
    if (child->kind == "Function") {
      FunctionSig sig;
      sig.defined = false;
      const string &name = child->value;
      if (name.empty()) {
        set_error("function without name");
        return false;
      }
      size_t idx = 0;
      if (name == "main") {
        sig.return_type = "int";
      } else {
        if (child->children.empty() || child->children[0]->kind != "Type") {
          set_error("function '" + name + "' has no return type");
          return false;
        }
        sig.return_type = child->children[0]->value;
        idx = 1;
      }
      if (idx < child->children.size() &&
          child->children[idx]->kind == "Params") {
        const ASTNode *params = child->children[idx].get();
        for (const auto &p : params->children) {
          if (p->kind != "Param" || p->children.empty()) {
            set_error("invalid parameter in function '" + name + "'");
            return false;
          }
          sig.params.push_back(p->children[0]->value);
        }
      }
      if (functions.count(name)) {
        set_error("duplicate function '" + name + "'");
        return false;
      }
      if (child->children.size() >= 3 ||
          (name == "main" && child->children.size() >= 1)) {
        sig.defined = true;
      }
      functions[name] = sig;
      continue;
    }
    if (child->kind == "GlobalDecl" || child->kind == "VarDecl") {
      if (!declare_variable_only(child))
        return false;
    }
  }
  return true;
}

bool SemanticAnalyzer::analyze_program(const ASTNode *root) {
  if (root->kind != "Program") {
    set_error("expected Program root");
    return false;
  }
  for (const auto &child_ptr : root->children) {
    const ASTNode *child = child_ptr.get();
    if (child->kind == "Function") {
      if (!analyze_function(child))
        return false;
    } else if (child->kind == "GlobalDecl" || child->kind == "VarDecl") {
      bool ok = true;
      string var_type = type_from_var_decl(child, ok);
      if (!ok)
        return false;
      if (!check_variable_init(child, var_type))
        return false;
    }
  }
  return true;
}

bool SemanticAnalyzer::analyze_function(const ASTNode *fn) {
  const string &name = fn->value;
  size_t idx = 0;
  if (name == "main") {
    current_return_type = "int";
  } else {
    if (fn->children.empty() || fn->children[0]->kind != "Type") {
      set_error("function '" + name + "' has no return type");
      return false;
    }
    current_return_type = fn->children[0]->value;
    idx = 1;
  }
  if (idx >= fn->children.size())
    return true;

  const ASTNode *params = nullptr;
  if (fn->children[idx]->kind == "Params") {
    params = fn->children[idx].get();
    ++idx;
  }
  const ASTNode *body = nullptr;
  if (idx < fn->children.size() && fn->children[idx]->kind == "Block")
    body = fn->children[idx].get();

  scopes.push_back({});
  if (params) {
    for (const auto &p : params->children) {
      if (p->kind != "Param" || p->children.empty()) {
        set_error("invalid parameter in function '" + name + "'");
        return false;
      }
      const string &pname = p->value;
      const string &ptype = p->children[0]->value;
      if (!declare_var(pname, ptype))
        return false;
    }
  }
  bool ok = true;
  if (body)
    ok = analyze_block(body);
  scopes.pop_back();
  return ok;
}

bool SemanticAnalyzer::analyze_block(const ASTNode *block) {
  if (block->kind != "Block") {
    set_error("expected Block");
    return false;
  }
  scopes.push_back({});
  for (const auto &st : block->children) {
    if (!analyze_statement(st.get())) {
      scopes.pop_back();
      return false;
    }
  }
  scopes.pop_back();
  return true;
}

bool SemanticAnalyzer::analyze_statement(const ASTNode *node) {
  if (!node)
    return true;
  const string &k = node->kind;
  if (k == "VarDecl")
    return analyze_variable_decl(node);
  if (k == "Assignment") {
    bool ok = true;
    string lhs = eval_lvalue(node->children.empty() ? nullptr
                                                    : node->children[0].get(),
                             ok);
    if (!ok)
      return false;
    string rhs = eval_expr(node->children.size() > 1 ? node->children[1].get()
                                                     : nullptr,
                           ok);
    if (!ok)
      return false;
    if (node->value != "=") {
      if ((!is_numeric(lhs) && !is_unknown(lhs)) ||
          (!is_numeric(rhs) && !is_unknown(rhs))) {
        set_error("compound assignment requires numeric types");
        return false;
      }
    }
    if (!can_assign(lhs, rhs)) {
      set_error("type mismatch in assignment");
      return false;
    }
    return true;
  }
  if (k == "Input") {
    for (const auto &c : node->children) {
      bool ok = true;
      eval_lvalue(c.get(), ok);
      if (!ok)
        return false;
    }
    return true;
  }
  if (k == "Output") {
    for (const auto &c : node->children) {
      bool ok = true;
      eval_expr(c.get(), ok);
      if (!ok)
        return false;
    }
    return true;
  }
  if (k == "If")
    return analyze_if(node);
  if (k == "For")
    return analyze_for(node);
  if (k == "While")
    return analyze_while(node);
  if (k == "DoWhile")
    return analyze_do_while(node);
  if (k == "Return")
    return analyze_return(node);
  if (k == "Break" || k == "Continue") {
    if (loop_depth == 0) {
      set_error(k + " outside loop");
      return false;
    }
    return true;
  }
  if (k == "Block")
    return analyze_block(node);
  if (k == "ArrayInsert" || k == "ArrayRemove")
    return analyze_array_operation(node);

  bool ok = true;
  eval_expr(node, ok);
  return ok;
}

bool SemanticAnalyzer::analyze_variable_decl(const ASTNode *node) {
  bool ok = true;
  string var_type = type_from_var_decl(node, ok);
  if (!ok)
    return false;
  if (!declare_var(node->value, var_type))
    return false;
  return check_variable_init(node, var_type);
}

bool SemanticAnalyzer::declare_variable_only(const ASTNode *node) {
  bool ok = true;
  string var_type = type_from_var_decl(node, ok);
  if (!ok)
    return false;
  return declare_var(node->value, var_type);
}

bool SemanticAnalyzer::check_variable_init(const ASTNode *node,
                                           const string &var_type) {
  const ASTNode *init = nullptr;
  for (const auto &c : node->children) {
    if (c->kind == "Init" && !c->children.empty())
      init = c->children[0].get();
  }
  if (!init)
    return true;

  if (init->kind == "ArrayInit" || init->kind == "ArrayInitSized") {
    if (!is_array_type(var_type)) {
      set_error("array initializer for non-array variable");
      return false;
    }
    if (init->kind == "ArrayInitSized") {
      bool ok_size = true;
      string size_type = eval_expr(init->children.empty() ? nullptr
                                                          : init->children[0]
                                                                .get(),
                                   ok_size);
      if (!ok_size)
        return false;
      if (size_type != "int" && !is_unknown(size_type)) {
        set_error("array size must be int");
        return false;
      }
      return true;
    }
    string elem_type = array_element_type(var_type);
    for (const auto &e : init->children) {
      bool ok_elem = true;
      string t = eval_expr(e.get(), ok_elem);
      if (!ok_elem)
        return false;
      if (!elem_type.empty() && !is_unknown(elem_type) &&
          !can_assign(elem_type, t)) {
        set_error("array element type mismatch");
        return false;
      }
    }
    return true;
  }

  bool ok_init = true;
  string init_type = eval_expr(init, ok_init);
  if (!ok_init)
    return false;
  if (!can_assign(var_type, init_type)) {
    set_error("type mismatch in initialization");
    return false;
  }
  return true;
}

bool SemanticAnalyzer::analyze_array_operation(const ASTNode *node) {
  const string &name = node->value;
  string base = lookup_var(name);
  if (base.empty()) {
    set_error("undeclared identifier '" + name + "'");
    return false;
  }
  if (!is_array_type(base)) {
    set_error("array operation on non-array '" + name + "'");
    return false;
  }
  if (node->children.empty())
    return true;
  bool ok = true;
  string idx_type = eval_expr(node->children[0].get(), ok);
  if (!ok)
    return false;
  if (idx_type != "int" && !is_unknown(idx_type)) {
    set_error("array index must be int");
    return false;
  }
  if (node->kind == "ArrayInsert") {
    if (node->children.size() < 2)
      return true;
    string elem_type = array_element_type(base);
    string val_type = eval_expr(node->children[1].get(), ok);
    if (!ok)
      return false;
    if (!elem_type.empty() && !is_unknown(elem_type) &&
        !can_assign(elem_type, val_type)) {
      set_error("array insert type mismatch");
      return false;
    }
  }
  return true;
}

bool SemanticAnalyzer::analyze_for(const ASTNode *node) {
  if (node->children.size() < 4) {
    set_error("invalid for statement");
    return false;
  }
  scopes.push_back({});
  const ASTNode *init = node->children[0].get();
  if (init->kind != "EmptyInit") {
    if (!analyze_statement(init)) {
      scopes.pop_back();
      return false;
    }
  }
  const ASTNode *cond = node->children[1].get();
  if (cond->kind != "EmptyCond") {
    if (!require_condition(cond)) {
      scopes.pop_back();
      return false;
    }
  }
  const ASTNode *step = node->children[2].get();
  if (step->kind != "EmptyStep") {
    bool ok = true;
    eval_expr(step, ok);
    if (!ok) {
      scopes.pop_back();
      return false;
    }
  }
  ++loop_depth;
  bool ok_body = analyze_statement(node->children[3].get());
  --loop_depth;
  scopes.pop_back();
  return ok_body;
}

bool SemanticAnalyzer::analyze_if(const ASTNode *node) {
  if (node->children.size() < 2) {
    set_error("invalid if statement");
    return false;
  }
  if (!require_condition(node->children[0].get()))
    return false;
  if (!analyze_statement(node->children[1].get()))
    return false;
  if (node->children.size() > 2)
    return analyze_statement(node->children[2].get());
  return true;
}

bool SemanticAnalyzer::analyze_while(const ASTNode *node) {
  if (node->children.size() < 2) {
    set_error("invalid while statement");
    return false;
  }
  if (!require_condition(node->children[0].get()))
    return false;
  ++loop_depth;
  bool ok = analyze_statement(node->children[1].get());
  --loop_depth;
  return ok;
}

bool SemanticAnalyzer::analyze_do_while(const ASTNode *node) {
  if (node->children.size() < 2) {
    set_error("invalid do-while statement");
    return false;
  }
  ++loop_depth;
  bool ok_body = analyze_statement(node->children[0].get());
  --loop_depth;
  if (!ok_body)
    return false;
  return require_condition(node->children[1].get());
}

bool SemanticAnalyzer::analyze_return(const ASTNode *node) {
  if (current_return_type.empty()) {
    set_error("return outside function");
    return false;
  }
  if (node->children.empty()) {
    if (current_return_type != "void") {
      set_error("missing return value");
      return false;
    }
    return true;
  }
  if (current_return_type == "void") {
    set_error("return with value in void function");
    return false;
  }
  bool ok = true;
  string expr_type = eval_expr(node->children[0].get(), ok);
  if (!ok)
    return false;
  if (!can_assign(current_return_type, expr_type)) {
    set_error("return type mismatch");
    return false;
  }
  return true;
}

bool SemanticAnalyzer::declare_var(const string &name, const string &type) {
  if (name.empty()) {
    set_error("empty variable name");
    return false;
  }
  if (scopes.empty())
    scopes.push_back({});
  auto &scope = scopes.back();
  if (scope.count(name)) {
    set_error("redefinition of '" + name + "'");
    return false;
  }
  scope[name] = type;
  return true;
}

string SemanticAnalyzer::lookup_var(const string &name) const {
  for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
    auto found = it->find(name);
    if (found != it->end())
      return found->second;
  }
  return "";
}

string SemanticAnalyzer::eval_expr(const ASTNode *node, bool &ok) {
  if (!node) {
    ok = false;
    set_error("invalid expression");
    return "unknown";
  }
  const string &k = node->kind;
  if (k == "Identifier") {
    string t = lookup_var(node->value);
    if (t.empty()) {
      set_error("undeclared identifier '" + node->value + "'");
      ok = false;
      return "unknown";
    }
    return t;
  }
  if (k == "Literal")
    return type_from_literal(node->value);
  if (k == "BinaryOp") {
    if (node->children.size() < 2) {
      set_error("invalid binary op");
      ok = false;
      return "unknown";
    }
    string op = node->value;
    string lt = eval_expr(node->children[0].get(), ok);
    if (!ok)
      return "unknown";
    string rt = eval_expr(node->children[1].get(), ok);
    if (!ok)
      return "unknown";

    if (op == "||" || op == "&&") {
      if (!is_bool(lt) && !is_unknown(lt)) {
        set_error("logical operator requires bool");
        ok = false;
      }
      if (!is_bool(rt) && !is_unknown(rt)) {
        set_error("logical operator requires bool");
        ok = false;
      }
      return "bool";
    }
    if (op == "==" || op == "!=") {
      if (is_array_type(lt) || is_array_type(rt)) {
        set_error("cannot compare arrays");
        ok = false;
        return "bool";
      }
      if (can_assign(lt, rt) || can_assign(rt, lt))
        return "bool";
      set_error("incompatible types in comparison");
      ok = false;
      return "bool";
    }
    if (op == "<" || op == ">" || op == "<=" || op == ">=") {
      if (!is_numeric(lt) && !is_unknown(lt)) {
        set_error("relational operator requires numeric");
        ok = false;
      }
      if (!is_numeric(rt) && !is_unknown(rt)) {
        set_error("relational operator requires numeric");
        ok = false;
      }
      return "bool";
    }
    if (op == "+" || op == "-" || op == "*" || op == "/" || op == "%") {
      if (!is_numeric(lt) && !is_unknown(lt)) {
        set_error("arithmetic operator requires numeric");
        ok = false;
      }
      if (!is_numeric(rt) && !is_unknown(rt)) {
        set_error("arithmetic operator requires numeric");
        ok = false;
      }
      if (op == "%" && (lt != "int" || rt != "int") &&
          !is_unknown(lt) && !is_unknown(rt)) {
        set_error("modulo requires int");
        ok = false;
      }
      if (lt == "float" || rt == "float")
        return "float";
      return "int";
    }
    set_error("unknown binary operator");
    ok = false;
    return "unknown";
  }
  if (k == "UnaryOp") {
    if (node->children.empty()) {
      set_error("invalid unary op");
      ok = false;
      return "unknown";
    }
    string op = node->value;
    string t = eval_expr(node->children[0].get(), ok);
    if (!ok)
      return "unknown";
    if (op == "!") {
      if (!is_bool(t) && !is_unknown(t)) {
        set_error("! requires bool");
        ok = false;
      }
      return "bool";
    }
    if (op == "+" || op == "-") {
      if (!is_numeric(t) && !is_unknown(t)) {
        set_error("unary operator requires numeric");
        ok = false;
      }
      return t;
    }
    if (op == "++" || op == "--") {
      bool lv_ok = true;
      eval_lvalue(node->children[0].get(), lv_ok);
      if (!lv_ok) {
        ok = false;
        return "unknown";
      }
      if (!is_numeric(t) && !is_unknown(t)) {
        set_error("increment requires numeric");
        ok = false;
      }
      return t;
    }
  }
  if (k == "PostfixOp") {
    if (node->children.empty()) {
      set_error("invalid postfix op");
      ok = false;
      return "unknown";
    }
    bool lv_ok = true;
    eval_lvalue(node->children[0].get(), lv_ok);
    if (!lv_ok) {
      ok = false;
      return "unknown";
    }
    string t = eval_expr(node->children[0].get(), ok);
    if (!ok)
      return "unknown";
    if (!is_numeric(t) && !is_unknown(t)) {
      set_error("postfix operator requires numeric");
      ok = false;
    }
    return t;
  }
  if (k == "Ternary") {
    if (node->children.size() < 3) {
      set_error("invalid ternary");
      ok = false;
      return "unknown";
    }
    if (!require_condition(node->children[0].get())) {
      ok = false;
      return "unknown";
    }
    string t1 = eval_expr(node->children[1].get(), ok);
    if (!ok)
      return "unknown";
    string t2 = eval_expr(node->children[2].get(), ok);
    if (!ok)
      return "unknown";
    if (can_assign(t1, t2))
      return t1;
    if (can_assign(t2, t1))
      return t2;
    set_error("ternary branches have incompatible types");
    ok = false;
    return "unknown";
  }
  if (k == "AssignmentExpr") {
    if (node->children.size() < 2) {
      set_error("invalid assignment expression");
      ok = false;
      return "unknown";
    }
    string lhs = eval_lvalue(node->children[0].get(), ok);
    if (!ok)
      return "unknown";
    string rhs = eval_expr(node->children[1].get(), ok);
    if (!ok)
      return "unknown";
    if (node->value != "=") {
      if ((!is_numeric(lhs) && !is_unknown(lhs)) ||
          (!is_numeric(rhs) && !is_unknown(rhs))) {
        set_error("compound assignment requires numeric types");
        ok = false;
        return "unknown";
      }
    }
    if (!can_assign(lhs, rhs)) {
      set_error("type mismatch in assignment");
      ok = false;
      return "unknown";
    }
    return lhs;
  }
  if (k == "Call") {
    if (node->children.empty()) {
      set_error("invalid function call");
      ok = false;
      return "unknown";
    }
    const ASTNode *callee = node->children[0].get();
    if (!callee || callee->kind != "Identifier") {
      set_error("call target must be identifier");
      ok = false;
      return "unknown";
    }
    const string &fname = callee->value;
    auto it = functions.find(fname);
    if (it == functions.end()) {
      set_error("unknown function '" + fname + "'");
      ok = false;
      return "unknown";
    }
    const FunctionSig &sig = it->second;
    if (node->children.size() - 1 != sig.params.size()) {
      set_error("argument count mismatch in call to '" + fname + "'");
      ok = false;
      return sig.return_type;
    }
    for (size_t i = 0; i < sig.params.size(); ++i) {
      string arg_t = eval_expr(node->children[i + 1].get(), ok);
      if (!ok)
        return sig.return_type;
      if (!can_assign(sig.params[i], arg_t)) {
        set_error("argument type mismatch in call to '" + fname + "'");
        ok = false;
        return sig.return_type;
      }
    }
    return sig.return_type;
  }
  if (k == "ArrayAccess") {
    if (node->children.size() < 2) {
      set_error("invalid array access");
      ok = false;
      return "unknown";
    }
    string base = eval_expr(node->children[0].get(), ok);
    if (!ok)
      return "unknown";
    if (!is_array_type(base) && !is_unknown(base)) {
      set_error("indexing non-array");
      ok = false;
      return "unknown";
    }
    string idx = eval_expr(node->children[1].get(), ok);
    if (!ok)
      return "unknown";
    if (idx != "int" && !is_unknown(idx)) {
      set_error("array index must be int");
      ok = false;
    }
    return array_element_type(base);
  }
  if (k == "ArrayInsertMethod" || k == "ArrayRemoveMethod") {
    if (node->children.empty()) {
      set_error("invalid array method");
      ok = false;
      return "unknown";
    }
    string base = eval_expr(node->children[0].get(), ok);
    if (!ok)
      return "unknown";
    if (!is_array_type(base) && !is_unknown(base)) {
      set_error("array method on non-array");
      ok = false;
      return "unknown";
    }
    if (node->children.size() > 1) {
      string idx = eval_expr(node->children[1].get(), ok);
      if (!ok)
        return "unknown";
      if (idx != "int" && !is_unknown(idx)) {
        set_error("array index must be int");
        ok = false;
      }
    }
    if (k == "ArrayInsertMethod" && node->children.size() > 2) {
      string elem_type = array_element_type(base);
      string val = eval_expr(node->children[2].get(), ok);
      if (!ok)
        return "unknown";
      if (!elem_type.empty() && !is_unknown(elem_type) &&
          !can_assign(elem_type, val)) {
        set_error("array insert type mismatch");
        ok = false;
      }
    }
    return "void";
  }
  if (k == "ArrayInit" || k == "ArrayInitSized")
    return "array";
  if (k == "ArrayElement") {
    bool ok_l = true;
    string t = eval_lvalue(node, ok_l);
    ok = ok_l;
    return t;
  }
  if (k == "Block") {
    if (!analyze_block(node)) {
      ok = false;
      return "unknown";
    }
    return "void";
  }
  set_error("unknown expression");
  ok = false;
  return "unknown";
}

string SemanticAnalyzer::eval_lvalue(const ASTNode *node, bool &ok) {
  if (!node) {
    set_error("invalid lvalue");
    ok = false;
    return "unknown";
  }
  if (node->kind == "Identifier") {
    string t = lookup_var(node->value);
    if (t.empty()) {
      set_error("undeclared identifier '" + node->value + "'");
      ok = false;
      return "unknown";
    }
    return t;
  }
  if (node->kind == "ArrayElement") {
    string base = lookup_var(node->value);
    if (base.empty()) {
      set_error("undeclared identifier '" + node->value + "'");
      ok = false;
      return "unknown";
    }
    if (!is_array_type(base) && !is_unknown(base)) {
      set_error("indexing non-array '" + node->value + "'");
      ok = false;
      return "unknown";
    }
    if (node->children.empty())
      return array_element_type(base);
    string idx = eval_expr(node->children[0].get(), ok);
    if (!ok)
      return "unknown";
    if (idx != "int" && !is_unknown(idx)) {
      set_error("array index must be int");
      ok = false;
    }
    return array_element_type(base);
  }
  if (node->kind == "ArrayAccess") {
    return eval_expr(node, ok);
  }
  set_error("invalid assignment target");
  ok = false;
  return "unknown";
}

bool SemanticAnalyzer::require_condition(const ASTNode *node) {
  bool ok = true;
  string t = eval_expr(node, ok);
  if (!ok)
    return false;
  if (is_bool(t) || is_numeric(t) || is_unknown(t))
    return true;
  set_error("condition must be bool or numeric");
  return false;
}

string SemanticAnalyzer::type_from_literal(const string &value) const {
  if (value == "true" || value == "false")
    return "bool";
  if (!value.empty() && value[0] == '"')
    return "string";
  if (!value.empty() && value[0] == '\'')
    return "char";
  return "int";
}

string SemanticAnalyzer::type_from_var_decl(const ASTNode *node,
                                            bool &ok) const {
  if (!node || node->children.empty() || node->children[0]->kind != "Type") {
    ok = false;
    return "unknown";
  }
  string base = node->children[0]->value;
  bool has_array = false;
  for (const auto &c : node->children) {
    if (c->kind == "ArraySpec") {
      has_array = true;
      break;
    }
  }
  if (has_array && !is_array_type(base))
    return base + "[]";
  return base;
}

bool SemanticAnalyzer::can_assign(const string &lhs, const string &rhs) const {
  if (is_unknown(lhs) || is_unknown(rhs))
    return true;
  if (lhs == rhs)
    return true;
  if (lhs == "float" && rhs == "int")
    return true;
  if (is_array_type(lhs) && is_array_type(rhs)) {
    if (lhs == "array" || rhs == "array")
      return true;
    return lhs == rhs;
  }
  return false;
}

bool SemanticAnalyzer::is_array_type(const string &t) const {
  return t == "array" || ends_with(t, "[]");
}

string SemanticAnalyzer::array_element_type(const string &t) const {
  if (t == "array")
    return "unknown";
  if (ends_with(t, "[]"))
    return t.substr(0, t.size() - 2);
  return "";
}

bool SemanticAnalyzer::is_numeric(const string &t) const {
  return t == "int" || t == "float" || t == "char";
}

bool SemanticAnalyzer::is_bool(const string &t) const { return t == "bool"; }

bool SemanticAnalyzer::is_string(const string &t) const {
  return t == "string";
}

bool SemanticAnalyzer::is_unknown(const string &t) const {
  return t.empty() || t == "unknown";
}
