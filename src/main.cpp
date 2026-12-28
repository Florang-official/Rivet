#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

struct Token {
    enum class Kind { Identifier, Number, String, Symbol, End };

    Kind kind;
    std::string text;
    std::size_t line;
};

class Lexer {
public:
    explicit Lexer(std::string source) : source_(std::move(source)) {}

    std::vector<Token> scan() {
        std::vector<Token> tokens;

        while (!at_end()) {
            char c = peek();

            if (c == ' ' || c == '\t' || c == '\r') {
                advance();
            } else if (c == '\n') {
                advance();
                ++line_;
            } else if (alpha(c) || c == '_') {
                tokens.push_back(identifier());
            } else if (digit(c)) {
                tokens.push_back(number());
            } else if (c == '"') {
                tokens.push_back(string_literal());
            } else {
                tokens.push_back(symbol());
            }
        }

        tokens.push_back({Token::Kind::End, "", line_});
        return tokens;
    }

private:
    std::string source_;
    std::size_t position_ = 0;
    std::size_t line_ = 1;

    bool at_end() const { return position_ >= source_.size(); }
    char peek() const { return at_end() ? '\0' : source_[position_]; }
    char advance() { return source_[position_++]; }

    static bool alpha(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    }

    static bool digit(char c) { return c >= '0' && c <= '9'; }

    Token identifier() {
        const auto start = position_;
        const auto token_line = line_;
        while (!at_end() && (alpha(peek()) || digit(peek()) || peek() == '_')) {
            advance();
        }
        return {Token::Kind::Identifier,
                source_.substr(start, position_ - start), token_line};
    }

    Token number() {
        const auto start = position_;
        const auto token_line = line_;
        while (!at_end() && digit(peek())) advance();
        return {Token::Kind::Number,
                source_.substr(start, position_ - start), token_line};
    }

    Token string_literal() {
        const auto token_line = line_;
        advance();
        std::string value;

        while (!at_end() && peek() != '"') {
            char c = advance();
            if (c == '\n') ++line_;

            if (c == '\\') {
                if (at_end()) fail(token_line, "unfinished string escape");
                const char escaped = advance();
                switch (escaped) {
                    case 'n': value.push_back('\n'); break;
                    case 't': value.push_back('\t'); break;
                    case '\\': value.push_back('\\'); break;
                    case '"': value.push_back('"'); break;
                    default:
                        fail(token_line,
                             std::string("unsupported escape sequence: \\") + escaped);
                }
            } else {
                value.push_back(c);
            }
        }

        if (at_end()) fail(token_line, "unterminated string literal");
        advance();
        return {Token::Kind::String, value, token_line};
    }

    Token symbol() {
        const auto token_line = line_;

        if (peek() == ':' && position_ + 1 < source_.size()
            && source_[position_ + 1] == ':') {
            advance();
            advance();
            return {Token::Kind::Symbol, "::", token_line};
        }

        return {Token::Kind::Symbol, std::string(1, advance()), token_line};
    }

    [[noreturn]] static void fail(std::size_t line, const std::string& message) {
        throw std::runtime_error("line " + std::to_string(line) + ": " + message);
    }
};

struct Expr {
    enum class Kind { Number, Variable, Unary, Binary };

    Kind kind;
    std::string text;
    std::unique_ptr<Expr> left;
    std::unique_ptr<Expr> right;
};

struct Statement {
    enum class Kind { Let, Assign, PrintString, PrintInteger };

    Kind kind;
    std::string name;
    std::string text;
    std::unique_ptr<Expr> expression;
    std::size_t line;
};

class Parser {
public:
    explicit Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

    std::vector<Statement> parse() {
        bool found_io = false;
        bool found_main = false;

        while (!check(Token::Kind::End)) {
            if (match("#")) {
                consume_identifier("include");
                consume("<");
                const Token library = consume(Token::Kind::Identifier, "library name");
                consume(">");

                if (library.text != "io") fail(library, "unknown built-in library");
                if (found_io) fail(library, "duplicate include <io>");
                found_io = true;
            } else if (match_identifier("fn")) {
                if (found_main) fail(current(), "only one function is supported");
                parse_main();
                found_main = true;
            } else {
                fail(current(), "expected #include or fn main()");
            }
        }

        if (!found_io) throw std::runtime_error("missing #include <io>");
        if (!found_main) throw std::runtime_error("missing fn main()");

        return std::move(statements_);
    }

private:
    std::vector<Token> tokens_;
    std::size_t position_ = 0;
    std::vector<Statement> statements_;
    std::vector<std::string> variables_;

    const Token& current() const { return tokens_[position_]; }
    const Token& previous() const { return tokens_[position_ - 1]; }

    bool check(Token::Kind kind) const { return current().kind == kind; }

    bool check(const std::string& text) const {
        return current().text == text;
    }

    bool match(const std::string& text) {
        if (check(text)) {
            ++position_;
            return true;
        }
        return false;
    }

    bool match_identifier(const std::string& text) {
        if (current().kind == Token::Kind::Identifier && current().text == text) {
            ++position_;
            return true;
        }
        return false;
    }

    Token consume(const std::string& text) {
        if (!match(text)) fail(current(), "expected '" + text + "'");
        return previous();
    }

    Token consume(Token::Kind kind, const std::string& expected) {
        if (!check(kind)) fail(current(), "expected " + expected);
        return tokens_[position_++];
    }

    Token consume_identifier(const std::string& text) {
        if (!match_identifier(text)) fail(current(), "expected '" + text + "'");
        return previous();
    }

    void optional_semicolon() { match(";"); }

    void parse_main() {
        consume_identifier("main");
        consume("(");
        consume(")");
        consume("{");

        while (!check("}") && !check(Token::Kind::End)) {
            parse_statement();
        }

        consume("}");
    }

    void parse_statement() {
        if (match_identifier("let")) {
            parse_let();
        } else if (match_identifier("io")) {
            parse_print();
        } else if (check(Token::Kind::Identifier)) {
            parse_assignment();
        } else {
            fail(current(), "expected let, assignment, or io::print(...)");
        }
    }

    void parse_let() {
        const Token name = consume(Token::Kind::Identifier, "variable name");
        const bool has_explicit_type = check(":");
        if (name.text == "io" || name.text == "let" || name.text == "fn") {
            fail(name, "reserved word cannot be used as a variable name");
        }

        if (std::find(variables_.begin(), variables_.end(), name.text) != variables_.end()) {
            fail(name, "variable already declared: " + name.text);
        }

        if (match(":")) {
            const Token type = consume(Token::Kind::Identifier, "type name");
            if (type.text != "int") {
                fail(type, "type '" + type.text +
                           "' is not supported yet; currently use int");
            }
        }

        consume("=");
        auto value = expression();
        optional_semicolon();

        if (!has_explicit_type) {
            std::cerr << "Rivet warning: line " << name.line
                      << ": inferred type int for '" << name.text
                      << "'; add ': int' to make the type explicit\n";
        }

        variables_.push_back(name.text);
        statements_.push_back({
            Statement::Kind::Let, name.text, "", std::move(value), name.line
        });
    }

    void parse_assignment() {
        const Token name = consume(Token::Kind::Identifier, "variable name");

        if (std::find(variables_.begin(), variables_.end(), name.text)
            == variables_.end()) {
            fail(name, "unknown variable: " + name.text);
        }

        consume("=");
        auto value = expression();
        optional_semicolon();
        statements_.push_back({
            Statement::Kind::Assign, name.text, "", std::move(value), name.line
        });
    }

    void parse_print() {
        consume("::");
        consume_identifier("print");
        consume("(");

        if (check(Token::Kind::String)) {
            const Token value = tokens_[position_++];
            consume(")");
            optional_semicolon();
            statements_.push_back({
                Statement::Kind::PrintString, "", value.text, nullptr, value.line
            });
            return;
        }

        auto value = expression();
        const std::size_t line = previous().line;
        consume(")");
        optional_semicolon();
        statements_.push_back({
            Statement::Kind::PrintInteger, "", "", std::move(value), line
        });
    }

    std::unique_ptr<Expr> expression() { return additive(); }

    std::unique_ptr<Expr> additive() {
        auto left = multiplicative();

        while (check("+") || check("-")) {
            const std::string op = current().text;
            ++position_;
            auto right = multiplicative();
            left = std::make_unique<Expr>(
                Expr{Expr::Kind::Binary, op, std::move(left), std::move(right)}
            );
        }

        return left;
    }

    std::unique_ptr<Expr> multiplicative() {
        auto left = unary();

        while (check("*") || check("/")) {
            const std::string op = current().text;
            ++position_;
            auto right = unary();
            left = std::make_unique<Expr>(
                Expr{Expr::Kind::Binary, op, std::move(left), std::move(right)}
            );
        }

        return left;
    }

    std::unique_ptr<Expr> unary() {
        if (match("-")) {
            return std::make_unique<Expr>(
                Expr{Expr::Kind::Unary, "-", unary(), nullptr}
            );
        }
        return primary();
    }

    std::unique_ptr<Expr> primary() {
        if (check(Token::Kind::Number)) {
            const Token token = tokens_[position_++];
            return std::make_unique<Expr>(
                Expr{Expr::Kind::Number, token.text, nullptr, nullptr}
            );
        }

        if (check(Token::Kind::Identifier)) {
            const Token token = tokens_[position_++];
            if (std::find(variables_.begin(), variables_.end(), token.text)
                == variables_.end()) {
                fail(token, "unknown variable: " + token.text);
            }
            return std::make_unique<Expr>(
                Expr{Expr::Kind::Variable, token.text, nullptr, nullptr}
            );
        }

        if (match("(")) {
            auto value = expression();
            consume(")");
            return value;
        }

        fail(current(), "expected integer, variable, or parenthesized expression");
    }

    [[noreturn]] static void fail(const Token& token, const std::string& message) {
        throw std::runtime_error("line " + std::to_string(token.line) + ": " + message);
    }
};

static std::string read_file(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("cannot open source file: " + path.string());
    std::ostringstream contents;
    contents << input.rdbuf();
    return contents.str();
}

static void write_file(const fs::path& path, const std::string& contents) {
    std::ofstream output(path, std::ios::binary);
    if (!output) throw std::runtime_error("cannot write file: " + path.string());
    output << contents;
}

static std::string bytes(const std::string& value, bool newline) {
    std::ostringstream output;
    bool first = true;

    for (unsigned char byte : value) {
        if (!first) output << ", ";
        output << static_cast<unsigned int>(byte);
        first = false;
    }

    if (newline) {
        if (!first) output << ", ";
        output << "10";
    }

    if (first && !newline) output << "0";
    return output.str();
}

static void emit_expression(std::ostringstream& out, const Expr& expr) {
    switch (expr.kind) {
        case Expr::Kind::Number:
            out << "    mov rax, " << expr.text << '\n';
            return;

        case Expr::Kind::Variable:
            out << "    mov rax, [rel var_" << expr.text << "]\n";
            return;

        case Expr::Kind::Unary:
            emit_expression(out, *expr.left);
            out << "    neg rax\n";
            return;

        case Expr::Kind::Binary:
            emit_expression(out, *expr.left);
            out << "    push rax\n";
            emit_expression(out, *expr.right);
            out << "    mov rcx, rax\n"
                << "    pop rax\n";

            if (expr.text == "+") out << "    add rax, rcx\n";
            else if (expr.text == "-") out << "    sub rax, rcx\n";
            else if (expr.text == "*") out << "    imul rax, rcx\n";
            else {
                out << "    cqo\n"
                    << "    idiv rcx\n";
            }
            return;
    }
}

static std::string make_assembly(const std::vector<Statement>& statements,
                                 const std::vector<std::string>& variables) {
    std::ostringstream out;

    out << "bits 64\ndefault rel\n\n"
        << "section .text\nglobal _start\n\n_start:\n";

    std::size_t string_count = 0;

    for (const auto& statement : statements) {
        if (statement.kind == Statement::Kind::Let ||
            statement.kind == Statement::Kind::Assign) {
            emit_expression(out, *statement.expression);
            out << "    mov [rel var_" << statement.name << "], rax\n";
        } else if (statement.kind == Statement::Kind::PrintInteger) {
            emit_expression(out, *statement.expression);
            out << "    call print_integer\n";
        } else {
            const std::string label = "message_" + std::to_string(string_count++);
            const std::size_t length = statement.text.size() + 1;
            out << "    mov eax, 1\n"
                << "    mov edi, 1\n"
                << "    lea rsi, [rel " << label << "]\n"
                << "    mov edx, " << length << "\n"
                << "    syscall\n";
        }
    }

    out << "    mov eax, 60\n"
        << "    xor edi, edi\n"
        << "    syscall\n\n"
        << "print_integer:\n"
        << "    ; Input: signed integer in RAX. Writes decimal digits and newline.\n"
        << "    lea rsi, [rel number_buffer + 63]\n"
        << "    mov byte [rsi], 10\n"
        << "    mov rbx, 10\n"
        << "    xor r8d, r8d\n"
        << "    test rax, rax\n"
        << "    jns .convert\n"
        << "    mov r8b, 1\n"
        << "    neg rax\n"
        << ".convert:\n"
        << "    xor edx, edx\n"
        << "    div rbx\n"
        << "    add dl, '0'\n"
        << "    dec rsi\n"
        << "    mov [rsi], dl\n"
        << "    test rax, rax\n"
        << "    jnz .convert\n"
        << "    test r8b, r8b\n"
        << "    jz .write\n"
        << "    dec rsi\n"
        << "    mov byte [rsi], '-'\n"
        << ".write:\n"
        << "    lea rdx, [rel number_buffer + 64]\n"
        << "    sub rdx, rsi\n"
        << "    mov eax, 1\n"
        << "    mov edi, 1\n"
        << "    syscall\n"
        << "    ret\n\n"
        << "section .data\n";

    string_count = 0;
    for (const auto& statement : statements) {
        if (statement.kind == Statement::Kind::PrintString) {
            out << "message_" << string_count++ << ": db "
                << bytes(statement.text, true) << '\n';
        }
    }

    out << "\nsection .bss\n"
        << "number_buffer: resb 64\n";

    for (const auto& variable : variables) {
        out << "var_" << variable << ": resq 1\n";
    }

    return out.str();
}

static std::string make_windows_assembly(
    const std::vector<Statement>& statements,
    const std::vector<std::string>& variables) {
    std::ostringstream out;

    out << "bits 64\ndefault rel\n"
        << "extern printf\n"
        << "global main\n\n"
        << "section .text\n"
        << "main:\n"
        << "    push rbp\n"
        << "    mov rbp, rsp\n"
        << "    sub rsp, 32\n";

    std::size_t string_count = 0;

    for (const auto& statement : statements) {
        if (statement.kind == Statement::Kind::Let ||
            statement.kind == Statement::Kind::Assign) {
            emit_expression(out, *statement.expression);
            out << "    mov [rel var_" << statement.name << "], rax\n";
        } else if (statement.kind == Statement::Kind::PrintInteger) {
            emit_expression(out, *statement.expression);
            out << "    mov rdx, rax\n"
                << "    lea rcx, [rel integer_format]\n"
                << "    xor eax, eax\n"
                << "    call printf\n";
        } else {
            const std::string label = "message_" + std::to_string(string_count++);
            out << "    lea rcx, [rel string_format]\n"
                << "    lea rdx, [rel " << label << "]\n"
                << "    xor eax, eax\n"
                << "    call printf\n";
        }
    }

    out << "    xor eax, eax\n"
        << "    add rsp, 32\n"
        << "    pop rbp\n"
        << "    ret\n\n"
        << "section .rdata\n"
        << "integer_format: db \"%lld\", 10, 0\n"
        << "string_format: db \"%s\", 10, 0\n";

    string_count = 0;
    for (const auto& statement : statements) {
        if (statement.kind == Statement::Kind::PrintString) {
            out << "message_" << string_count++ << ": db "
                << bytes(statement.text, true) << '\n';
        }
    }

    out << "\nsection .bss\n";
    for (const auto& variable : variables) {
        out << "var_" << variable << ": resq 1\n";
    }

    return out.str();
}

static std::string make_bootloader_assembly(
    const std::vector<Statement>& statements) {
    std::ostringstream out;
    std::size_t count = 0;

    for (const auto& statement : statements) {
        if (statement.kind != Statement::Kind::PrintString) {
            throw std::runtime_error(
                "bootloader zatím podporuje pouze io::print(\"text\")");
        }
        ++count;
    }

    out << "bits 16\n"
        << "org 0x7c00\n"
        << "start:\n"
        << "    cli\n"
        << "    xor ax, ax\n"
        << "    mov ds, ax\n"
        << "    mov es, ax\n"
        << "    mov ss, ax\n"
        << "    mov sp, 0x7c00\n"
        << "    sti\n";

    std::size_t index = 0;
    for (const auto& statement : statements) {
        out << "    mov si, message_" << index++ << "\n"
            << "    call print_string\n";
    }

    out << "hang:\n"
        << "    hlt\n"
        << "    jmp hang\n"
        << "print_string:\n"
        << "    lodsb\n"
        << "    test al, al\n"
        << "    jz .done\n"
        << "    mov ah, 0x0e\n"
        << "    int 0x10\n"
        << "    jmp print_string\n"
        << ".done:\n"
        << "    ret\n"
        << "message_data:\n";

    index = 0;
    for (const auto& statement : statements) {
        out << "message_" << index++ << ": db "
            << bytes(statement.text, true) << '\n';
    }

    out << "times 510-($-$$) db 0\n"
        << "dw 0xaa55\n";
    return out.str();
}

static std::string shell_quote(const std::string& value) {
    std::string result = "'";
    for (char c : value) {
        if (c == '\'') result += "'\\''";
        else result.push_back(c);
    }
    result.push_back('\'');
    return result;
}

static int run_command(const std::string& command) {
    std::cout << "  " << command << '\n';
    return std::system(command.c_str());
}

int main(int argc, char** argv) {
    try {
        std::string target = "linux";
        int source_index = 1;
        int output_index = 2;

        if (argc >= 2 && std::string(argv[1]) == "--target") {
            if (argc < 4 || argc > 5) {
                std::cerr << "Usage: rivet --target <linux|windows|bootloader> "
                             "<source.rv> [output-name]\n";
                return 2;
            }
            target = argv[2];
            if (target != "linux" && target != "windows" &&
                target != "bootloader") {
                std::cerr << "Rivet error: unsupported target: " << target << '\n';
                return 2;
            }
            source_index = 3;
            output_index = 4;
        } else if (argc < 2 || argc > 3) {
            std::cerr << "Rivet compiler\n"
                         "Usage: rivet <source.rv> [output-name]\n"
                         "   or: rivet --target <linux|windows|bootloader> "
                         "<source.rv> [output-name]\n";
            return 2;
        }

        const fs::path source_path = argv[source_index];
        std::string output_name =
            argc > output_index ? argv[output_index] : source_path.stem().string();

        if (target == "windows" &&
            fs::path(output_name).extension() != ".exe") {
            output_name += ".exe";
        }
        if (target == "bootloader" &&
            fs::path(output_name).extension() != ".img") {
            output_name += ".img";
        }

        Lexer lexer(read_file(source_path));
        Parser parser(lexer.scan());
        auto statements = parser.parse();

        std::vector<std::string> variables;
        for (const auto& statement : statements) {
            if (statement.kind == Statement::Kind::Let) {
                variables.push_back(statement.name);
            }
        }

        const fs::path asm_path = output_name + ".asm";
        const fs::path object_path =
            target == "windows" ? output_name + ".obj" : output_name + ".o";
        const fs::path executable_path = output_name;

        if (target == "bootloader") {
            write_file(asm_path, make_bootloader_assembly(statements));
            std::cout << "Rivet: generating BIOS boot sector\n";
            if (run_command("nasm -f bin " + shell_quote(asm_path.string())
                            + " -o " + shell_quote(executable_path.string())) != 0) {
                throw std::runtime_error("NASM failed");
            }
        } else {
            const std::string assembly = target == "windows"
                ? make_windows_assembly(statements, variables)
                : make_assembly(statements, variables);
            write_file(asm_path, assembly);

            if (target == "windows") {
                std::cout << "Rivet: generating Windows x86-64 program\n";
                if (run_command("nasm -f win64 " + shell_quote(asm_path.string())
                                + " -o " + shell_quote(object_path.string())) != 0) {
                    throw std::runtime_error("NASM failed");
                }
                if (run_command("x86_64-w64-mingw32-g++ "
                                + shell_quote(object_path.string())
                                + " -o " + shell_quote(executable_path.string())) != 0) {
                    throw std::runtime_error("Windows linker failed");
                }
            } else {
                std::cout << "Rivet: generating Linux x86-64 program\n";
                if (run_command("nasm -f elf64 " + shell_quote(asm_path.string())
                                + " -o " + shell_quote(object_path.string())) != 0) {
                    throw std::runtime_error("NASM failed");
                }
                if (run_command("ld " + shell_quote(object_path.string())
                                + " -o " + shell_quote(executable_path.string())) != 0) {
                    throw std::runtime_error("linker failed");
                }
            }
        }

        std::cout << "Built: " << executable_path.string() << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Rivet error: " << error.what() << '\n';
        return 1;
    }
}
