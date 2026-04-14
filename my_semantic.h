#pragma once

#include "my_sintaxer.h"
#include <string>
#include <unordered_map>
#include <vector>

class SemanticAnalyzer {
public:
  bool analyze(const ASTNode *root);
  std::string error() const { return last_error; }

private:
  struct FunctionSig {
    std::string return_type;
    std::vector<std::string> params;
    bool defined = false;
  };

  std::string last_error;
  std::vector<std::unordered_map<std::string, std::string>> scopes;
  std::unordered_map<std::string, FunctionSig> functions;
  std::string current_return_type;
  int loop_depth = 0;

  bool collect_program(const ASTNode *root);
  bool analyze_program(const ASTNode *root);
  bool analyze_function(const ASTNode *fn);
  bool analyze_block(const ASTNode *block);
  bool analyze_statement(const ASTNode *node);
  bool analyze_variable_decl(const ASTNode *node);
  bool declare_variable_only(const ASTNode *node);
  bool check_variable_init(const ASTNode *node, const std::string &var_type);
  bool analyze_array_operation(const ASTNode *node);
  bool analyze_for(const ASTNode *node);
  bool analyze_if(const ASTNode *node);
  bool analyze_while(const ASTNode *node);
  bool analyze_do_while(const ASTNode *node);
  bool analyze_return(const ASTNode *node);

  bool declare_var(const std::string &name, const std::string &type);
  std::string lookup_var(const std::string &name) const;
  std::string eval_expr(const ASTNode *node, bool &ok);
  std::string eval_lvalue(const ASTNode *node, bool &ok);
  bool require_condition(const ASTNode *node);

  std::string type_from_literal(const std::string &value) const;
  std::string type_from_var_decl(const ASTNode *node, bool &ok) const;
  bool can_assign(const std::string &lhs, const std::string &rhs) const;
  bool is_array_type(const std::string &t) const;
  std::string array_element_type(const std::string &t) const;
  bool is_numeric(const std::string &t) const;
  bool is_bool(const std::string &t) const;
  bool is_string(const std::string &t) const;
  bool is_unknown(const std::string &t) const;
  void set_error(const std::string &msg);
};
