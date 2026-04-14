#include "my_sintaxer.h"
#include <memory>

using std::make_unique;

namespace {
unique_ptr<ASTNode> make_node(const string &kind, const string &value = "") {
  auto n = make_unique<ASTNode>();
  n->kind = kind;
  n->value = value;
  return n;
}
} // namespace

// Базовые хелперы для безопасного доступа к потоку токенов.
Token Sintaxer::current() const {
  if (pos < tokens.size())
    return tokens[pos];
  return {};
}

// Посмотреть токен на смещении, не двигая позицию.
Token Sintaxer::peek(size_t offset) const {
  size_t idx = pos + offset;
  if (idx < tokens.size())
    return tokens[idx];
  return {};
}

bool Sintaxer::eof() const { return pos >= tokens.size(); }
// проверяет, что мы не в конце файла и что значение текущего токена равно val.
bool Sintaxer::match(const string &val) const {
  return !eof() && current().value == val;
}

// проверка на то что совпадает ли текущий токен со строкой
bool Sintaxer::accept(const string &val) {
  if (match(val)) {
    ++pos;
    return true;
  }
  return false;
}

bool Sintaxer::accept_any(const vector<string> &vals) {
  for (const auto &v : vals) {
    if (accept(v))
      return true;
  }
  return false;
}

bool Sintaxer::expect(const string &val, const string &context) {
  if (accept(val))
    return true;
  set_error("ожидалось '" + val + "' (" + context + ")");
  return false;
}

bool Sintaxer::is_identifier_token(const Token &tok) const {
  return tok.type == Identifier;
}

// Проверка, что строка — оператор присваивания.
bool Sintaxer::is_assignment_operator(const string &val) const {
  static const set<string> ops = {
      "=", "+=", "-=", "*=", "/=", "%=", "^=", "|=", "&="};
  return ops.count(val);
}

bool Sintaxer::is_literal_token(const Token &tok) const {
  if (tok.type == Number || tok.type == String || tok.type == Char)
    return true;
  if (tok.type == Keyword && (tok.value == "true" || tok.value == "false"))
    return true;
  return false;
}

bool Sintaxer::is_type_token(const Token &tok) const {
  static const set<string> types = {"int",  "float", "string", "char",
                                    "bool", "void",  "array"};
  return tok.type == Keyword and types.count(tok.value);
}

// FIRST(Expression): что может начинать выражение
bool Sintaxer::is_expression_start(const Token &tok) const {
  if (tok.value.empty())
    return false;
  if (is_identifier_token(tok) || is_literal_token(tok))
    return true;
  if (tok.value == "(")
    return true;
  if (tok.value == "!" || tok.value == "-" || tok.value == "+" ||
      tok.value == "++" || tok.value == "--")
    return true;
  return false;
}

// Предикат для "идентификатор . (insert|remove)"
bool Sintaxer::is_array_operation_start() const {
  if (!is_identifier_token(current()))
    return false;
  if (peek(1).value != ".")
    return false;
  string method = peek(2).value;
  return method == "insert" || method == "remove";
}

// Предикат для присваивания: идентификатор или индекс, затем оператор
// присваивания
bool Sintaxer::is_assignment_statement_start() const {
  if (!is_identifier_token(current()))
    return false;
  string next = peek(1).value;
  if (next.empty())
    return false;
  if (is_assignment_operator(next))
    return true;
  if (next != "[")
    return false;

  // Ищем закрывающую ']' и проверяем, что за ней стоит оператор присваивания
  int bracket_depth = 1;
  for (size_t i = pos + 2; i < tokens.size(); ++i) {
    const string &v = tokens[i].value;
    if (v == "[")
      ++bracket_depth;
    else if (v == "]") {
      --bracket_depth;
      if (bracket_depth == 0) {
        if (i + 1 < tokens.size())
          return is_assignment_operator(tokens[i + 1].value);
        return false;
      }
    }
  }
  return false;
}

// проверка на объявления функции: тип + имя + '(' и не main
bool Sintaxer::is_function_decl_start() const {
  if (!is_type_token(current()))
    return false;
  Token name = peek(1);
  if (!is_identifier_token(name) || name.value == "main")
    return false;
  return peek(2).value == "(";
}

void Sintaxer::set_error(const string &msg) {
  if (last_error.empty())
    last_error = "Строка " + std::to_string(current_line()) + ": " + msg;
}

int Sintaxer::current_line() const {
  if (pos < tokens.size())
    return tokens[pos].line;
  if (!tokens.empty())
    return tokens.back().line;
  return 1;
}

void Sintaxer::read_all_tokens() {
  tokens.clear();
  pos = 0;
  while (true) {
    Token token = lex.get_token();
    if (token.value.empty())
      break;
    tokens.push_back(token);
  }
}

bool Sintaxer::parse() {
  last_error.clear();
  ast_root.reset();
  read_all_tokens();
  pos = 0;
  unique_ptr<ASTNode> root;
  if (!parse_program(root))
    return false;
  if (!eof()) {
    set_error("лишние токены после программы");
    return false;
  }
  ast_root = std::move(root);
  return true;
}


bool Sintaxer::parse_program(unique_ptr<ASTNode> &node) {
  auto program = make_node("Program");
  while (!eof()) {
    if (match("int") && pos + 1 < tokens.size() &&
        tokens[pos + 1].value == "main") {
      break;
    }
    // Выбор ветки по предиктивным условиям, без откатов
    if (is_function_decl_start()) {
      unique_ptr<ASTNode> func;
      if (!parse_function(func))
        return false;
      program->children.push_back(std::move(func));
      continue;
    }
    if (is_type_token(current())) {
      unique_ptr<ASTNode> glob;
      if (!parse_variable_declaration(glob))
        return false;
      if (!expect(";", "global declaration"))
        return false;
      glob->kind = "GlobalDecl";
      program->children.push_back(std::move(glob));
      continue;
    }
    break;
  }

  if (!(accept("int") and accept("main") and expect("(", "main") &&
        expect(")", "main") && expect("{", "main"))) {
    set_error("ожидалось объявление int main()");
    return false;
  }
  auto main_fn = make_node("Function", "main");
  auto body = make_node("Block");
  if (!parse_statements(body->children))
    return false;
  if (!expect("}", "end of main"))
    return false;
  main_fn->children.push_back(std::move(body));
  program->children.push_back(std::move(main_fn));
  node = std::move(program);
  return true;
}

bool Sintaxer::parse_function(unique_ptr<ASTNode> &node) {
  if (!is_type_token(current()))
    return false;
  string type = current().value;
  ++pos;
  if (!is_identifier_token(current()) || current().value == "main") {
    set_error("ожидалось имя функции");
    return false;
  }
  string name = current().value;
  ++pos;
  if (!expect("(", "function"))
    return false;
  vector<unique_ptr<ASTNode>> params;
  if (!parse_paraments(params))
    return false;
  if (!expect(")", "function"))
    return false;
  auto func = make_node("Function", name);
  auto type_node = make_node("Type", type);
  func->children.push_back(std::move(type_node));
  auto params_node = make_node("Params");
  for (auto &p : params)
    params_node->children.push_back(std::move(p));
  func->children.push_back(std::move(params_node));

  if (accept(";")) {
    node = std::move(func);
    return true;
  }
  if (!expect("{", "function body"))
    return false;
  auto body = make_node("Block");
  if (!parse_statements(body->children))
    return false;
  if (!expect("}", "function body"))
    return false;
  func->children.push_back(std::move(body));
  node = std::move(func);
  return true;
}

bool Sintaxer::parse_paraments(vector<unique_ptr<ASTNode>> &params) {
  // Параметры могут отсутствовать.
  if (!is_type_token(current()))
    return true;
  unique_ptr<ASTNode> param;
  if (!parse_paramet(param))
    return false;
  params.push_back(std::move(param));
  while (accept(",")) {
    if (!parse_paramet(param))
      return false;
    params.push_back(std::move(param));
  }
  return true;
}

bool Sintaxer::parse_paramet(unique_ptr<ASTNode> &node) {
  if (!is_type_token(current()))
    return false;
  string type = current().value;
  ++pos;
  if (!is_identifier_token(current())) {
    set_error("ожидалось имя параметра");
    return false;
  }
  string name = current().value;
  ++pos;
  node = make_node("Param", name);
  node->children.push_back(make_node("Type", type));
  return true;
}

bool Sintaxer::parse_statements(vector<unique_ptr<ASTNode>> &nodes) {
  while (!eof() && !match("}")) {
    unique_ptr<ASTNode> st;
    if (!parse_statement(st))
      return false;
    nodes.push_back(std::move(st));
  }
  return true;
}

bool Sintaxer::parse_statement(unique_ptr<ASTNode> &node) {
  // Выбор правила по FIRST/FOLLOW-предикатам, без возврата позиции.
  if (is_type_token(current())) {
    if (!parse_variable_declaration(node))
      return false;
    return expect(";", "declaration end");
  }
  if (match("if"))
    return parse_if_statement(node);
  if (match("for"))
    return parse_for_statement(node);
  if (match("while"))
    return parse_while_statement(node);
  if (match("do"))
    return parse_do_while_statement(node);
  if (match("return")) {
    if (!parse_return_statement(node))
      return false;
    return expect(";", "return");
  }
  if (match("cin")) {
    if (!parse_input_statement(node))
      return false;
    return expect(";", "cin");
  }
  if (match("cout")) {
    if (!parse_output_statement(node))
      return false;
    return expect(";", "cout");
  }
  if (match("break")) {
    accept("break");
    node = make_node("Break");
    return expect(";", "break");
  }
  if (match("continue")) {
    accept("continue");
    node = make_node("Continue");
    return expect(";", "continue");
  }
  if (accept("{"))
    return parse_block(node);
  if (is_array_operation_start()) {
    if (!parse_array_operation(node))
      return false;
    return expect(";", "array operation");
  }
  if (is_assignment_statement_start()) {
    if (!parse_assignment_statement(node))
      return false;
    return expect(";", "assignment");
  }
  if (is_expression_start(current())) {
    if (!parse_expression(node))
      return false;
    return expect(";", "expression");
  }

  set_error("неизвестный оператор");
  return false;
}

bool Sintaxer::parse_block(unique_ptr<ASTNode> &node) {
  auto block = make_node("Block");
  if (!parse_statements(block->children))
    return false;
  if (!expect("}", "block"))
    return false;
  node = std::move(block);
  return true;
}

bool Sintaxer::parse_variable_declaration(unique_ptr<ASTNode> &node) {
  if (!is_type_token(current()))
    return false;
  string type = current().value;
  ++pos;
  if (!is_identifier_token(current())) {
    set_error("ожидалось имя переменной");
    return false;
  }
  string name = current().value;
  ++pos;

  auto decl = make_node("VarDecl", name);
  decl->children.push_back(make_node("Type", type));

  if (accept("[")) {
    auto array_node = make_node("ArraySpec");
    if (!match("]")) {
      unique_ptr<ASTNode> size_expr;
      if (!parse_expression(size_expr))
        return false;
      array_node->children.push_back(std::move(size_expr));
    }
    if (!expect("]", "array size"))
      return false;
    decl->children.push_back(std::move(array_node));
    if (accept("=")) {
      unique_ptr<ASTNode> init;
      if (match("{") || match("[")) {
        if (!parse_array_initializer(init))
          return false;
      } else {
        if (!parse_expression(init))
          return false;
      }
      decl->children.push_back(make_node("Init"));
      decl->children.back()->children.push_back(std::move(init));
    }
    node = std::move(decl);
    return true;
  }

  if (accept("=")) {
    unique_ptr<ASTNode> init;
    if (match("{") || match("[")) {
      if (!parse_array_initializer(init))
        return false;
    } else {
      if (!parse_expression(init))
        return false;
    }
    decl->children.push_back(make_node("Init"));
    decl->children.back()->children.push_back(std::move(init));
  }
  node = std::move(decl);
  return true;
}

bool Sintaxer::parse_array_initializer(unique_ptr<ASTNode> &node) {
  if (accept("{")) {
    auto init = make_node("ArrayInit");
    if (!match("}")) {
      vector<unique_ptr<ASTNode>> elems;
      if (!parse_expression_list(elems))
        return false;
      for (auto &e : elems)
        init->children.push_back(std::move(e));
    }
    if (!expect("}", "array initializer"))
      return false;
    node = std::move(init);
    return true;
  }
  if (accept("[")) {
    auto init = make_node("ArrayInitSized");
    unique_ptr<ASTNode> expr;
    if (!parse_expression(expr))
      return false;
    if (!expect("]", "array initializer"))
      return false;
    init->children.push_back(std::move(expr));
    node = std::move(init);
    return true;
  }
  set_error("ожидался инициализатор массива");
  return false;
}

bool Sintaxer::parse_expression_list(vector<unique_ptr<ASTNode>> &nodes) {
  unique_ptr<ASTNode> expr;
  if (!parse_expression(expr))
    return false;
  nodes.push_back(std::move(expr));
  while (accept(",")) {
    if (!parse_expression(expr))
      return false;
    nodes.push_back(std::move(expr));
  }
  return true;
}

bool Sintaxer::parse_assignment_statement(unique_ptr<ASTNode> &node) {
  if (!is_identifier_token(current()))
    return false;
  string id = current().value;
  ++pos;

  unique_ptr<ASTNode> lhs;
  if (accept("[")) {
    unique_ptr<ASTNode> idx;
    if (!parse_expression(idx))
      return false;
    if (!expect("]", "array element"))
      return false;
    lhs = make_node("ArrayElement", id);
    lhs->children.push_back(std::move(idx));
  } else {
    lhs = make_node("Identifier", id);
  }

  if (!accept_any({"=", "+=", "-=", "*=", "/=", "%=", "^=", "|=", "&="})) {
    set_error("ожидался оператор присваивания");
    return false;
  }
  string op = tokens[pos - 1].value;

  unique_ptr<ASTNode> rhs;
  if (!parse_expression(rhs))
    return false;
  auto assign = make_node("Assignment", op);
  assign->children.push_back(std::move(lhs));
  assign->children.push_back(std::move(rhs));
  node = std::move(assign);
  return true;
}

bool Sintaxer::parse_input_statement(unique_ptr<ASTNode> &node) {
  if (!accept("cin"))
    return false;
  if (!accept(">>")) {
    set_error("ожидалось >> после cin");
    return false;
  }
  auto input = make_node("Input");
  auto parse_input_expression = [&](unique_ptr<ASTNode> &out) -> bool {
    if (is_identifier_token(current())) {
      string id = current().value;
      ++pos;
      if (accept("[")) {
        unique_ptr<ASTNode> idx;
        if (!parse_expression(idx))
          return false;
        if (!expect("]", "array element"))
          return false;
        out = make_node("ArrayElement", id);
        out->children.push_back(std::move(idx));
      } else {
        out = make_node("Identifier", id);
      }
      return true;
    }
    set_error("ожидался идентификатор во вводе");
    return false;
  };

  unique_ptr<ASTNode> expr;
  if (!parse_input_expression(expr))
    return false;
  input->children.push_back(std::move(expr));
  while (accept(">>")) {
    if (!parse_input_expression(expr))
      return false;
    input->children.push_back(std::move(expr));
  }
  node = std::move(input);
  return true;
}

bool Sintaxer::parse_output_statement(unique_ptr<ASTNode> &node) {
  if (!accept("cout"))
    return false;
  if (!accept("<<")) {
    set_error("ожидалось << после cout");
    return false;
  }
  auto output = make_node("Output");
  unique_ptr<ASTNode> expr;
  if (!parse_expression(expr))
    return false;
  output->children.push_back(std::move(expr));
  while (accept("<<")) {
    if (!parse_expression(expr))
      return false;
    output->children.push_back(std::move(expr));
  }
  node = std::move(output);
  return true;
}

bool Sintaxer::parse_array_operation(unique_ptr<ASTNode> &node) {
  if (!is_identifier_token(current()))
    return false;
  string id = current().value;
  ++pos;
  if (!accept("."))
    return false;
  if (accept("insert")) {
    if (!expect("(", "insert"))
      return false;
    unique_ptr<ASTNode> idx, val;
    if (!parse_expression(idx))
      return false;
    if (!expect(",", "insert"))
      return false;
    if (!parse_expression(val))
      return false;
    if (!expect(")", "insert"))
      return false;
    auto ins = make_node("ArrayInsert", id);
    ins->children.push_back(std::move(idx));
    ins->children.push_back(std::move(val));
    node = std::move(ins);
    return true;
  } else if (accept("remove")) {
    if (!expect("(", "remove"))
      return false;
    unique_ptr<ASTNode> idx;
    if (!parse_expression(idx))
      return false;
    if (!expect(")", "remove"))
      return false;
    auto rem = make_node("ArrayRemove", id);
    rem->children.push_back(std::move(idx));
    node = std::move(rem);
    return true;
  }
  set_error("ожидалось insert/remove");
  return false;
}

bool Sintaxer::parse_if_statement(unique_ptr<ASTNode> &node) {
  if (!accept("if"))
    return false;
  if (!expect("(", "if"))
    return false;
  unique_ptr<ASTNode> cond;
  if (!parse_expression(cond))
    return false;
  if (!expect(")", "if"))
    return false;
  unique_ptr<ASTNode> then_branch;
  if (!parse_statement(then_branch))
    return false;
  auto ifnode = make_node("If");
  ifnode->children.push_back(std::move(cond));
  ifnode->children.push_back(std::move(then_branch));
  if (accept("else")) {
    unique_ptr<ASTNode> else_branch;
    if (!parse_statement(else_branch))
      return false;
    ifnode->children.push_back(std::move(else_branch));
  }
  node = std::move(ifnode);
  return true;
}

bool Sintaxer::parse_for_statement(unique_ptr<ASTNode> &node) {
  if (!accept("for"))
    return false;
  if (!expect("(", "for"))
    return false;

  auto fornode = make_node("For");
  unique_ptr<ASTNode> init;
  // Init: декларация, присваивание или пусто.
  if (is_type_token(current())) {
    if (!parse_variable_declaration(init))
      return false;
    if (!expect(";", "for init"))
      return false;
    fornode->children.push_back(std::move(init));
  } else if (is_assignment_statement_start()) {
    if (!parse_assignment_statement(init))
      return false;
    if (!expect(";", "for init"))
      return false;
    fornode->children.push_back(std::move(init));
  } else if (accept(";")) {
    fornode->children.push_back(make_node("EmptyInit"));
  } else {
    set_error("ожидалась инициализация в for");
    return false;
  }

  unique_ptr<ASTNode> cond;
  if (!match(";")) {
    if (!parse_expression(cond))
      return false;
  } else {
    cond = make_node("EmptyCond");
  }
  if (!expect(";", "for condition"))
    return false;
  fornode->children.push_back(std::move(cond));

  unique_ptr<ASTNode> step;
  if (!match(")")) {
    if (!parse_expression(step))
      return false;
  } else {
    step = make_node("EmptyStep");
  }
  if (!expect(")", "for increment"))
    return false;
  fornode->children.push_back(std::move(step));

  unique_ptr<ASTNode> body;
  if (!parse_statement(body))
    return false;
  fornode->children.push_back(std::move(body));
  node = std::move(fornode);
  return true;
}

bool Sintaxer::parse_while_statement(unique_ptr<ASTNode> &node) {
  if (!accept("while"))
    return false;
  if (!expect("(", "while"))
    return false;
  unique_ptr<ASTNode> cond;
  if (!parse_expression(cond))
    return false;
  if (!expect(")", "while"))
    return false;
  unique_ptr<ASTNode> body;
  if (!parse_statement(body))
    return false;
  auto wh = make_node("While");
  wh->children.push_back(std::move(cond));
  wh->children.push_back(std::move(body));
  node = std::move(wh);
  return true;
}

bool Sintaxer::parse_do_while_statement(unique_ptr<ASTNode> &node) {
  if (!accept("do"))
    return false;
  unique_ptr<ASTNode> body;
  if (!parse_statement(body))
    return false;
  if (!expect("while", "do-while"))
    return false;
  if (!expect("(", "do-while"))
    return false;
  unique_ptr<ASTNode> cond;
  if (!parse_expression(cond))
    return false;
  if (!expect(")", "do-while"))
    return false;
  if (!expect(";", "do-while"))
    return false;
  auto dwh = make_node("DoWhile");
  dwh->children.push_back(std::move(body));
  dwh->children.push_back(std::move(cond));
  node = std::move(dwh);
  return true;
}

bool Sintaxer::parse_return_statement(unique_ptr<ASTNode> &node) {
  if (!accept("return"))
    return false;
  auto ret = make_node("Return");
  if (!match(";")) {
    unique_ptr<ASTNode> expr;
    if (!parse_expression(expr))
      return false;
    ret->children.push_back(std::move(expr));
  }
  node = std::move(ret);
  return true;
}

bool Sintaxer::parse_expression(unique_ptr<ASTNode> &node) {
  return parse_assignment_expression(node);
}

bool Sintaxer::parse_assignment_expression(unique_ptr<ASTNode> &node) {
  unique_ptr<ASTNode> lhs;
  // Сначала разбираем "обычное" выражение.
  if (!parse_conditional_expression(lhs))
    return false;
  // Если дальше оператор присваивания — это assignment expression.
  if (accept_any({"=", "+=", "-=", "*=", "/=", "%=", "^=", "|=", "&="})) {
    string op = tokens[pos - 1].value;
    unique_ptr<ASTNode> rhs;
    if (!parse_assignment_expression(rhs))
      return false;
    auto assign = make_node("AssignmentExpr", op);
    assign->children.push_back(std::move(lhs));
    assign->children.push_back(std::move(rhs));
    node = std::move(assign);
    return true;
  }
  node = std::move(lhs);
  return true;
}

bool Sintaxer::parse_conditional_expression(unique_ptr<ASTNode> &node) {
  unique_ptr<ASTNode> cond;
  if (!parse_logical_or_expression(cond))
    return false;
  if (accept("?")) {
    unique_ptr<ASTNode> then_expr;
    if (!parse_expression(then_expr))
      return false;
    if (!expect(":", "ternary"))
      return false;
    unique_ptr<ASTNode> else_expr;
    if (!parse_conditional_expression(else_expr))
      return false;
    auto tern = make_node("Ternary");
    tern->children.push_back(std::move(cond));
    tern->children.push_back(std::move(then_expr));
    tern->children.push_back(std::move(else_expr));
    node = std::move(tern);
    return true;
  }
  node = std::move(cond);
  return true;
}

bool Sintaxer::parse_logical_or_expression(unique_ptr<ASTNode> &node) {
  unique_ptr<ASTNode> left;
  if (!parse_logical_and_expression(left))
    return false;
  while (accept("||")) {
    unique_ptr<ASTNode> right;
    if (!parse_logical_and_expression(right))
      return false;
    auto op = make_node("BinaryOp", "||");
    op->children.push_back(std::move(left));
    op->children.push_back(std::move(right));
    left = std::move(op);
  }
  node = std::move(left);
  return true;
}

bool Sintaxer::parse_logical_and_expression(unique_ptr<ASTNode> &node) {
  unique_ptr<ASTNode> left;
  if (!parse_equality_expression(left))
    return false;
  while (accept("&&")) {
    unique_ptr<ASTNode> right;
    if (!parse_equality_expression(right))
      return false;
    auto op = make_node("BinaryOp", "&&");
    op->children.push_back(std::move(left));
    op->children.push_back(std::move(right));
    left = std::move(op);
  }
  node = std::move(left);
  return true;
}

bool Sintaxer::parse_equality_expression(unique_ptr<ASTNode> &node) {
  unique_ptr<ASTNode> left;
  if (!parse_relational_expression(left))
    return false;
  while (accept("==") || accept("!=")) {
    string op = tokens[pos - 1].value;
    unique_ptr<ASTNode> right;
    if (!parse_relational_expression(right))
      return false;
    auto bin = make_node("BinaryOp", op);
    bin->children.push_back(std::move(left));
    bin->children.push_back(std::move(right));
    left = std::move(bin);
  }
  node = std::move(left);
  return true;
}

bool Sintaxer::parse_relational_expression(unique_ptr<ASTNode> &node) {
  unique_ptr<ASTNode> left;
  if (!parse_additive_expression(left))
    return false;
  while (accept("<") || accept(">") || accept("<=") || accept(">=")) {
    string op = tokens[pos - 1].value;
    unique_ptr<ASTNode> right;
    if (!parse_additive_expression(right))
      return false;
    auto bin = make_node("BinaryOp", op);
    bin->children.push_back(std::move(left));
    bin->children.push_back(std::move(right));
    left = std::move(bin);
  }
  node = std::move(left);
  return true;
}

bool Sintaxer::parse_additive_expression(unique_ptr<ASTNode> &node) {
  unique_ptr<ASTNode> left;
  if (!parse_multiplicative_expression(left))
    return false;
  while (accept("+") || accept("-")) {
    string op = tokens[pos - 1].value;
    unique_ptr<ASTNode> right;
    if (!parse_multiplicative_expression(right))
      return false;
    auto bin = make_node("BinaryOp", op);
    bin->children.push_back(std::move(left));
    bin->children.push_back(std::move(right));
    left = std::move(bin);
  }
  node = std::move(left);
  return true;
}

bool Sintaxer::parse_multiplicative_expression(unique_ptr<ASTNode> &node) {
  unique_ptr<ASTNode> left;
  if (!parse_unary_expression(left))
    return false;
  while (accept("*") || accept("/") || accept("%")) {
    string op = tokens[pos - 1].value;
    unique_ptr<ASTNode> right;
    if (!parse_unary_expression(right))
      return false;
    auto bin = make_node("BinaryOp", op);
    bin->children.push_back(std::move(left));
    bin->children.push_back(std::move(right));
    left = std::move(bin);
  }
  node = std::move(left);
  return true;
}

bool Sintaxer::parse_unary_expression(unique_ptr<ASTNode> &node) {
  if (accept("!") || accept("-") || accept("+") || accept("++") ||
      accept("--")) {
    string op = tokens[pos - 1].value;
    unique_ptr<ASTNode> operand;
    if (!parse_unary_expression(operand))
      return false;
    auto un = make_node("UnaryOp", op);
    un->children.push_back(std::move(operand));
    node = std::move(un);
    return true;
  }
  return parse_postfix_expression(node);
}

bool Sintaxer::parse_postfix_expression(unique_ptr<ASTNode> &node) {
  unique_ptr<ASTNode> base;
  if (!parse_primary_expression(base))
    return false;
  while (true) {
    if (accept("[")) {
      if (!parse_array_element_tail(base, std::move(base)))
        return false;
      continue;
    }
    if (accept("(")) {
      if (!parse_function_call_tail(base, std::move(base)))
        return false;
      continue;
    }
    if (accept("++") || accept("--")) {
      string op = tokens[pos - 1].value == "++" ? "post++" : "post--";
      auto post = make_node("PostfixOp", op);
      post->children.push_back(std::move(base));
      base = std::move(post);
      continue;
    }
    if (accept(".")) {
      if (accept("insert")) {
        if (!expect("(", "insert method"))
          return false;
        unique_ptr<ASTNode> idx, val;
        if (!parse_expression(idx))
          return false;
        if (!expect(",", "insert method"))
          return false;
        if (!parse_expression(val))
          return false;
        if (!expect(")", "insert method"))
          return false;
        auto ins = make_node("ArrayInsertMethod");
        ins->children.push_back(std::move(base));
        ins->children.push_back(std::move(idx));
        ins->children.push_back(std::move(val));
        base = std::move(ins);
        continue;
      }
      if (accept("remove")) {
        if (!expect("(", "remove method"))
          return false;
        unique_ptr<ASTNode> idx;
        if (!parse_expression(idx))
          return false;
        if (!expect(")", "remove method"))
          return false;
        auto rem = make_node("ArrayRemoveMethod");
        rem->children.push_back(std::move(base));
        rem->children.push_back(std::move(idx));
        base = std::move(rem);
        continue;
      }
      set_error("ожидался метод массива");
      return false;
    }
    break;
  }
  node = std::move(base);
  return true;
}

bool Sintaxer::parse_primary_expression(unique_ptr<ASTNode> &node) {
  if (accept("(")) {
    unique_ptr<ASTNode> expr;
    if (!parse_expression(expr))
      return false;
    if (!expect(")", "parentheses"))
      return false;
    node = std::move(expr);
    return true;
  }
  if (!eof() && is_identifier_token(current())) {
    node = make_node("Identifier", current().value);
    ++pos;
    return true;
  }
  if (!eof() && is_literal_token(current())) {
    node = make_node("Literal", current().value);
    ++pos;
    return true;
  }
  set_error("ожидалось первичное выражение");
  return false;
}

bool Sintaxer::parse_function_call_tail(unique_ptr<ASTNode> &node,
                                        unique_ptr<ASTNode> callee) {
  auto call = make_node("Call");
  call->children.push_back(std::move(callee));
  if (!match(")")) {
    vector<unique_ptr<ASTNode>> args;
    if (!parse_argument_list(args))
      return false;
    for (auto &a : args)
      call->children.push_back(std::move(a));
  }
  if (!expect(")", "function"))
    return false;
  node = std::move(call);
  return true;
}

bool Sintaxer::parse_argument_list(vector<unique_ptr<ASTNode>> &args) {
  unique_ptr<ASTNode> expr;
  if (!parse_assignment_expression(expr))
    return false;
  args.push_back(std::move(expr));
  while (accept(",")) {
    if (!parse_assignment_expression(expr))
      return false;
    args.push_back(std::move(expr));
  }
  return true;
}

bool Sintaxer::parse_array_element_tail(unique_ptr<ASTNode> &node,
                                        unique_ptr<ASTNode> base) {
  unique_ptr<ASTNode> idx;
  if (!parse_expression(idx))
    return false;
  if (!expect("]", "indexing"))
    return false;
  auto arr = make_node("ArrayAccess");
  arr->children.push_back(std::move(base));
  arr->children.push_back(std::move(idx));
  node = std::move(arr);
  return true;
}

void Sintaxer::print_ast(std::ostream &out) const {
  if (!ast_root) {
    out << "<empty ast>\n";
    return;
  }
  std::deque<std::pair<const ASTNode *, size_t>> dq;
  dq.push_back({ast_root.get(), 0});
  size_t current_level = 0;
  out << "Level 0: ";
  while (!dq.empty()) {
    auto [node, level] = dq.front();
    dq.pop_front();
    if (level != current_level) {
      current_level = level;
      out << "\nLevel " << current_level << ": ";
    }
    out << node->kind;
    if (!node->value.empty())
      out << "(" << node->value << ")";
    out << "  ";
    for (const auto &child : node->children) {
      dq.push_back({child.get(), level + 1});
    }
  }
  out << "\n";
}
