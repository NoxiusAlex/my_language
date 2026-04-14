#include "my_lexer.h"
#include <bits/stdc++.h>
#include <memory>
#include <vector>

using namespace std;

typedef long long ll;
typedef unsigned long ul;

struct ASTNode {
  string kind;
  string value;
  vector<unique_ptr<ASTNode>> children;
};

class Sintaxer {
private:
  string kSourcePath = "main.uwu";
  Lexer lex;
  vector<Token> tokens;
  size_t pos = 0;
  string last_error;
  unique_ptr<ASTNode> ast_root;

  bool parse_program(unique_ptr<ASTNode> &node);
  bool parse_function(unique_ptr<ASTNode> &node);
  bool parse_paraments(vector<unique_ptr<ASTNode>> &params);
  bool parse_paramet(unique_ptr<ASTNode> &node);
  bool parse_statements(vector<unique_ptr<ASTNode>> &nodes);
  bool parse_statement(unique_ptr<ASTNode> &node);
  bool parse_block(unique_ptr<ASTNode> &node);

  bool parse_variable_declaration(unique_ptr<ASTNode> &node);
  bool parse_array_initializer(unique_ptr<ASTNode> &node);
  bool parse_expression_list(vector<unique_ptr<ASTNode>> &nodes);
  bool parse_assignment_statement(unique_ptr<ASTNode> &node);
  bool parse_input_statement(unique_ptr<ASTNode> &node);
  bool parse_output_statement(unique_ptr<ASTNode> &node);
  bool parse_array_operation(unique_ptr<ASTNode> &node);

  bool parse_if_statement(unique_ptr<ASTNode> &node);
  bool parse_for_statement(unique_ptr<ASTNode> &node);
  bool parse_while_statement(unique_ptr<ASTNode> &node);
  bool parse_do_while_statement(unique_ptr<ASTNode> &node);
  bool parse_return_statement(unique_ptr<ASTNode> &node);

  bool parse_expression(unique_ptr<ASTNode> &node);
  bool parse_assignment_expression(unique_ptr<ASTNode> &node);
  bool parse_conditional_expression(unique_ptr<ASTNode> &node);
  bool parse_logical_or_expression(unique_ptr<ASTNode> &node);
  bool parse_logical_and_expression(unique_ptr<ASTNode> &node);
  bool parse_equality_expression(unique_ptr<ASTNode> &node);
  bool parse_relational_expression(unique_ptr<ASTNode> &node);
  bool parse_additive_expression(unique_ptr<ASTNode> &node);
  bool parse_multiplicative_expression(unique_ptr<ASTNode> &node);
  bool parse_unary_expression(unique_ptr<ASTNode> &node);
  bool parse_postfix_expression(unique_ptr<ASTNode> &node);
  bool parse_primary_expression(unique_ptr<ASTNode> &node);
  bool parse_function_call_tail(unique_ptr<ASTNode> &node,
                                unique_ptr<ASTNode> callee);
  bool parse_argument_list(vector<unique_ptr<ASTNode>> &args);
  bool parse_array_element_tail(unique_ptr<ASTNode> &node,
                                unique_ptr<ASTNode> base);

  Token peek(size_t offset) const;
  bool is_assignment_operator(const string &val) const;
  bool is_expression_start(const Token &tok) const;
  bool is_assignment_statement_start() const;
  bool is_array_operation_start() const;
  bool is_function_decl_start() const;
  bool is_type_token(const Token &tok) const;
  bool is_identifier_token(const Token &tok) const;
  bool is_literal_token(const Token &tok) const;
  bool match(const string &val) const;
  bool accept(const string &val);
  bool accept_any(const vector<string> &vals);
  bool expect(const string &val, const string &context);
  Token current() const;
  int current_line() const;
  bool eof() const;
  void set_error(const string &msg);
  void read_all_tokens();

public:
  explicit Sintaxer(const string &sourcePath = "main.uwu")
      : kSourcePath(sourcePath), lex(kSourcePath) {}

  bool parse();
  string error() const { return last_error; }
  const ASTNode *root() const { return ast_root.get(); }
  void print_ast(std::ostream &out = std::cout) const;
};
