#include <pongocad/lisp/Interpreter.hpp>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <deque>
#include <filesystem>
#include <map>
#include <string>
#include <thread>

using namespace pongocad::lisp;

namespace {

/// Answers with what is prepared and remembers what it was told.
class Prepared final : public Host {
public:
    void print(std::string_view text) override { printed += text; }
    Answer ask(const Question& question) override {
        asked.push_back(question);
        if (answers.empty()) {
            throw Stopped{};
        }
        auto out = answers.front();
        answers.pop_front();
        return out;
    }
    void command(const std::vector<CommandInput>& inputs) override { commands.push_back(inputs); }
    Variable variable(const std::string& name) override { return variables.contains(name) ? variables[name] : Variable{}; }
    bool setVariable(const std::string& name, const Variable& value) override {
        if (!variables.contains(name)) {
            return false;
        }
        variables[name] = value;
        return true;
    }
    std::optional<ObjectName> lastObject() override { return ObjectName{42}; }
    void withDrawing(const std::function<void(Drawing&)>&) override {}
    std::optional<std::string> chooseFile(const FileQuestion& question) override { return question.isNew ? std::optional{"C:\\new." + question.extensions} : std::nullopt; }
    std::optional<std::string> environment(const std::string& name) override { return name == "HERE" ? std::optional<std::string>{"yes"} : std::nullopt; }
    void alert(std::string_view text) override { alerts.emplace_back(text); }
    std::optional<std::string> findFile(const std::string& name) override { return name == "other.lsp" ? std::optional<std::string>{"C:/other.lsp"} : std::nullopt; }
    std::optional<std::string> sourceOf(const std::string& name) override {
        return name == "other" ? std::optional<std::string>{"(defun twice (x) (* 2 x)) 'loaded"} : std::nullopt;
    }

    std::string printed{};
    std::vector<Question> asked{};
    std::deque<Answer> answers{};
    std::vector<std::vector<CommandInput>> commands{};
    std::map<std::string, Variable> variables{{"OSMODE", std::int32_t{35}}, {"CLAYER", std::string{"0"}}};
    std::vector<std::string> alerts{};
};

std::string result(std::string_view source, Prepared& host) {
    Interpreter lisp{host};
    const auto out = lisp.run(source);
    return out ? *out : "; " + out.error().message;
}
std::string result(std::string_view source) {
    Prepared host;
    return result(source, host);
}

} // namespace

TEST_CASE("AutoLISP counts with whole numbers and with fractions", "[lisp]") {
    CHECK(result("(+ 1 2 3)") == "6");
    CHECK(result("(+ 1 2.0)") == "3.0");
    CHECK(result("(/ 7 2)") == "3");
    CHECK(result("(/ 7 2.0)") == "3.5");
    CHECK(result("(- 5)") == "-5");
    CHECK(result("(* 100000 100000)") == "1.0e+10");
    CHECK(result("(rem 7 3)") == "1");
    CHECK(result("(/ 1 0)") == "; divide by zero");
    CHECK(result("(rem -2147483648 -1)") == "0");
    CHECK(result("(expt 2 10)") == "1024");
    CHECK(result("(sqrt 16)") == "4.0");
    CHECK(result("(fix 3.9)") == "3");
    CHECK(result("(max 1 5 2.0)") == "5.0");
    CHECK(result("(1+ 5)") == "6");
    CHECK(result("(= 1 1.0)") == "T");
    CHECK(result("(< 1 2 3)") == "T");
    CHECK(result("(< 1 3 2)") == "nil");
    CHECK(result("(= \"a\" \"a\")") == "T");
    CHECK(result("(logior 1 2 4)") == "7");
    CHECK(result("(angle '(0 0) '(0 -5))") == "4.71239");
    CHECK(result("(polar '(1 1) 0.0 5)") == "(6.0 1.0 0.0)");
    CHECK(result("(inters '(0 0) '(10 10) '(0 10) '(10 0))") == "(5.0 5.0 0.0)");
    CHECK(result("(inters '(0 0) '(1 1) '(0 10) '(10 0))") == "nil");
    CHECK(result("(inters '(0 0) '(1 1) '(0 10) '(10 0) nil)") == "(5.0 5.0 0.0)");
}

TEST_CASE("AutoLISP works with lists", "[lisp]") {
    CHECK(result("(cons 1 '(2 3))") == "(1 2 3)");
    CHECK(result("(cons 0 \"LINE\")") == "(0 . \"LINE\")");
    CHECK(result("'(1 . (2 3))") == "(1 2 3)");
    CHECK(result("(cadr '(1 2 3))") == "2");
    CHECK(result("(cddr '(1 2 3))") == "(3)");
    CHECK(result("(caddr '(1 2 3))") == "3");
    CHECK(result("(car nil)") == "nil");
    CHECK(result("(car 5)") == "; bad argument type: listp 5");
    CHECK(result("(cdr (assoc 8 '((0 . \"LINE\") (8 . \"walls\"))))") == "\"walls\"");
    CHECK(result("(append '(1 2) nil '(3))") == "(1 2 3)");
    CHECK(result("(reverse '(1 2 3))") == "(3 2 1)");
    CHECK(result("(nth 1 '(a b c))") == "B");
    CHECK(result("(member 2 '(1 2 3))") == "(2 3)");
    CHECK(result("(subst 9 2 '(1 2 2))") == "(1 9 9)");
    CHECK(result("(mapcar '+ '(1 2 3) '(10 20))") == "(11 22)");
    CHECK(result("(mapcar '(lambda (x) (* x x)) '(1 2 3))") == "(1 4 9)");
    CHECK(result("(apply '+ '(1 2 3))") == "6");
    CHECK(result("(vl-sort '(3 1 2 1) '<)") == "(1 1 2 3)");
    CHECK(result("(length (vl-sort '(3 1 2 1) '(lambda (a b) T)))") == "4"); // a comparison that contradicts itself
    CHECK(result("(vl-remove-if 'minusp '(1 -2 3))") == "(1 3)");
    CHECK(result("(vl-position 'b '(a b))") == "1");
    CHECK(result("(equal '(1.0 2.0) '(1 2.00001) 0.001)") == "T");
    CHECK(result("(equal '(1.0 2.0) '(1 2.00001))") == "nil");
    CHECK(result("(type '(1))") == "LIST");
}

TEST_CASE("AutoLISP works with texts", "[lisp]") {
    CHECK(result("(strcat \"a\" \"\\\"b\")") == "\"a\\\"b\"");
    CHECK(result("(strlen \"żółw\")") == "4");
    CHECK(result("(strcase \"żółw\")") == "\"ŻÓŁW\"");
    CHECK(result("(strcase \"ŻÓŁW\" T)") == "\"żółw\"");
    CHECK(result("(substr \"żółw\" 2 2)") == "\"ół\"");
    CHECK(result("(ascii \"A\")") == "65");
    CHECK(result("(chr 65)") == "\"A\"");
    CHECK(result("(atoi \"12abc\")") == "12");
    CHECK(result("(atof \"-1.5e2x\")") == "-150.0");
    CHECK(result("(rtos 2.5 2 3)") == "\"2.5\"");
    CHECK(result("(rtos 2.0 2 3)") == "\"2\"");
    CHECK(result("(rtos -0.0001 2 2)") == "\"0\"");
    CHECK(result("(rtos 15.5 4 2)") == "\"1'-3 1/2\\\"\"");
    CHECK(result("(rtos 1e300 4 8)").size() > 100);
    CHECK(result("(angtos pi 0 2)") == "\"180\"");
    CHECK(result("(angtos (/ pi 7) 1 4)") == "\"25d42'51\\\"\"");
    CHECK(result("(angtos (/ pi 4) 4 0)") == "\"N 45d E\"");
    CHECK(result("(distof \"3 1/2\")") == "3.5");
    CHECK(result("(distof \"abc\")") == "nil");
    CHECK(result("(angtof \"180\")") == "3.14159");
    CHECK(result("(read \"(a 1)\")") == "(A 1)");
    CHECK(result("(vl-string-search \"b\" \"abc\")") == "1");
    CHECK(result("(vl-string-subst \"X\" \"b\" \"abcb\")") == "\"aXcb\"");
    CHECK(result("(vl-string-trim \" \" \"  a b \")") == "\"a b\"");
    CHECK(result("(vl-string-trim \" \" \"\")") == "\"\"");
    CHECK(result("(wcmatch \"WALL-12\" \"WALL-##\")") == "T");
    CHECK(result("(wcmatch \"WALL-1\" \"DOOR*,WALL*\")") == "T");
    CHECK(result("(wcmatch \"WALL\" \"~W*\")") == "nil");
    CHECK(result("(wcmatch \"abc\" \"a[~x-z]c\")") == "T");
    CHECK(result("(wcmatch \"a,b\" \"a`,b\")") == "T");
    CHECK(result("(wcmatch \"\" \"\")") == "T");
}

TEST_CASE("AutoLISP defines functions with variables of their own", "[lisp]") {
    CHECK(result("(defun f (x / y) (setq y (* x 2)) (+ y 1)) (f 5)") == "11");
    CHECK(result("(setq y 7) (defun f (/ y) (setq y 1)) (f) y") == "7");
    CHECK(result("(defun fact (n) (if (< n 2) 1 (* n (fact (1- n))))) (fact 5)") == "120");
    CHECK(result("(setq i 0) (while (< i 5) (setq i (1+ i))) i") == "5");
    CHECK(result("(setq s 0) (foreach n '(1 2 3) (setq s (+ s n))) s") == "6");
    CHECK(result("(cond ((= 1 2) 'a) (T 'b))") == "B");
    CHECK(result("(and 1 nil 2)") == "nil");
    CHECK(result("(or nil 2)") == "T");
    CHECK(result("(defun c:test () (princ)) (c:test)").empty());
    CHECK(result("; a comment\n;| over\nlines |; 5") == "5");
}

TEST_CASE("AutoLISP says what is wrong and where", "[lisp]") {
    Prepared host;
    Interpreter lisp{host};
    const auto missing = lisp.run("(setq a 1)\n(defun f ()\n  (vla-get-layer a))\n(f)");
    REQUIRE_FALSE(missing);
    CHECK(missing.error().kind == Failure::Kind::NoFunction);
    CHECK(missing.error().subject == "VLA-GET-LAYER");
    CHECK(missing.error().line == 3);

    const auto open = lisp.run("(+ 1 2)\n(defun f (");
    REQUIRE_FALSE(open);
    CHECK(open.error().kind == Failure::Kind::Syntax);
    CHECK(open.error().line == 2);
    const auto outside = lisp.run("(setq a 1)\n\n(car a)");
    REQUIRE_FALSE(outside);
    CHECK(outside.error().line == 3);
    CHECK(result(")") == "; extra right paren on input");
    CHECK(result("(car)") == "; too few arguments");
    CHECK(result("(load \"none\")") == "; LOAD failed: \"none\"");
    CHECK(result("(load \"none\" 'no)") == "NO");
    CHECK(result("(load \"other\") (twice 4)") == "8");
}

TEST_CASE("The error function of a program puts back what it changed", "[lisp]") {
    Prepared host;
    Interpreter lisp{host};
    const auto out = lisp.run(R"((defun c:x (/ *error* old)
        (defun *error* (msg) (setvar "OSMODE" old) (princ msg))
        (setq old (getvar "OSMODE"))
        (setvar "OSMODE" 0)
        (getpoint "\nPoint: "))
      (c:x))");
    REQUIRE_FALSE(out);
    CHECK(out.error().kind == Failure::Kind::Stopped);
    CHECK(out.error().told);
    CHECK(host.printed == "Function cancelled");
    CHECK(std::get<std::int32_t>(host.variables["OSMODE"]) == 35);
    CHECK(lisp.run("(vl-catch-all-error-message (vl-catch-all-apply '/ '(1 0)))").value() == "\"divide by zero\"");
}

TEST_CASE("AutoLISP asks and gives answers to commands", "[lisp]") {
    Prepared host;
    host.answers = {Point{1, 2, 0}, 5.0, std::string{"Tak"}, std::monostate{}, 3.0, std::string{"some text"}};
    CHECK(result(R"((setq p (getpoint '(0 0) "\nFrom: ") r (getdist p "\nRadius: "))
        (initget 1 "Tak Nie _Yes No")
        (setq k (getkword "\nSure? [Tak/Nie]: "))
        (setq none (getreal))
        (setq n (getint) s (getstring T "Text: "))
        (command "_.CIRCLE" p r pause (entlast) (list (entlast) p) "")
        (command)
        (list k none n s))", host) == "(\"Yes\" nil 3 \"some text\")");
    REQUIRE(host.asked.size() == 6);
    CHECK(host.asked[0].prompt == "\nFrom: ");
    CHECK(host.asked[0].base.has_value());
    CHECK(host.asked[2].keywords == std::vector<std::string>{"Tak", "Nie"});
    CHECK(host.asked[2].needsAnswer);
    CHECK_FALSE(host.asked[3].needsAnswer);
    REQUIRE(host.commands.size() == 2);
    const auto& circle = host.commands[0];
    REQUIRE(circle.size() == 7);
    CHECK(std::get<std::string>(circle[0]) == "_.CIRCLE");
    CHECK(std::get<Point>(circle[1]) == Point{1, 2, 0});
    CHECK(std::get<double>(circle[2]) == 5.0);
    CHECK(std::holds_alternative<Pause>(circle[3]));
    CHECK(std::get<Pointed>(circle[4]).object == ObjectName{42});
    CHECK(std::get<Pointed>(circle[5]).at.has_value());
    CHECK(std::get<std::string>(circle[6]).empty());
    CHECK(host.commands[1].empty());
}

TEST_CASE("A program without an end is stopped, and one that takes too much gives up", "[lisp]") {
    Prepared host;
    Interpreter lisp{host};
    std::thread later{[&] {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds{50};
        while (std::chrono::steady_clock::now() < end) { // not sleep_for: the library that comes with Qt lacks what it needs
            std::this_thread::yield();
        }
        lisp.stop();
    }};
    const auto endless = lisp.run("(while T (vl-catch-all-apply '(lambda () (while T (setq x 1)))))");
    later.join();
    REQUIRE_FALSE(endless);
    CHECK(endless.error().kind == Failure::Kind::Stopped);
    lisp.ready();
    CHECK(lisp.run("(+ 1 1)").value() == "2");

    CHECK(result("(defun f () (f)) (f)") == "; LISP stack overflow");
    Interpreter small{host, Limits{.depth = 200, .cells = 1000}};
    const auto full = small.run("(while T (setq a (cons 1 a)))");
    REQUIRE_FALSE(full);
    CHECK(full.error().message == "insufficient node space");
    CHECK(small.run("(setq a nil) (length (list 1 2 3))").value() == "3");
    CHECK(result("(setq s \"abcdefgh\") (while T (setq s (strcat s s)))") == "; string too long");
    CHECK(result("(setq i 0) (while (< i 300000) (setq a (cons i a) i (1+ i))) (setq a nil)") == "nil"); // a long list goes away
    CHECK(result(std::string(100'000, '(')).starts_with("; "));
    CHECK(result(std::string(100'000, '\'')).starts_with("; "));
}

TEST_CASE("The commands of a file are found without running it", "[lisp]") {
    const auto found = commandsIn("(alert \"no\")\n; Draws a wall\n(defun c:wall (/ p)\n (princ))\n(defun helper (x) x)\n(defun C:Door () nil)\n(defun c:no (x) x)");
    REQUIRE(found);
    REQUIRE(found->size() == 2);
    CHECK(found->at(0).name == "WALL");
    CHECK(found->at(0).title == "Draws a wall");
    CHECK(found->at(1).name == "DOOR");
    CHECK(found->at(1).title.empty());
    CHECK_FALSE(commandsIn("(defun c:x ("));
}

TEST_CASE("The filter of (ssget) joins and compares", "[lisp]") {
    const Record circle{{0, std::string{"CIRCLE"}}, {8, std::string{"Walls-1"}}, {10, Point{5.0, 7.0, 0.0}}, {40, 2.5}};
    const auto test = [](const char* word) { return Group{-4, std::string{word}}; };
    const auto is = [&](std::vector<Group> filter) { return passes(circle, filter); };
    CHECK(is({}));
    CHECK(is({{0, std::string{"LINE,CIRCLE"}}, {8, std::string{"walls*"}}}));
    CHECK_FALSE(is({{0, std::string{"LINE"}}}));
    CHECK(is({test("<OR"), {0, std::string{"LINE"}}, {40, 2.5}, test("OR>")}));
    CHECK_FALSE(is({test("<NOT"), {0, std::string{"CIRCLE"}}, test("NOT>")}));
    CHECK(is({test("<XOR"), {0, std::string{"LINE"}}, {40, 2.5}, test("XOR>")}));
    CHECK(is({test("<or"), test("<and"), {0, std::string{"CIRCLE"}}, test(">"), {40, 9.0}, test("and>"), {8, std::string{"Walls-1"}}, test("or>")}));
    CHECK(is({test(">="), {40, 2.5}, test("<"), {40, std::int32_t{3}}}));
    CHECK(is({test(">,<,*"), {10, Point{4.0, 8.0, 99.0}}}));
    CHECK_FALSE(is({test(">,>,*"), {10, Point{4.0, 8.0, 0.0}}}));
    CHECK(is({{62, std::int32_t{256}}, {6, std::string{"ByLayer"}}})); // left out of the object
    CHECK_FALSE(is({{62, std::int32_t{1}}}));
    CHECK_FALSE(is({{-3, std::string{"APP"}}}));
    CHECK_FALSE(is({test("<AND")  , {0, std::string{"LINE"}}})); // not closed
    CHECK(is({test(">=")})  == false);
}

TEST_CASE("Selection sets are kept by name and changed in place", "[lisp]") {
    CHECK(result("(setq s (ssadd)) (ssadd (entlast) s) (ssadd (entlast) s) (sslength s)") == "1");
    CHECK(result("(setq s (ssadd (entlast))) (list (type s) (eq (ssname s 0) (entlast)) (ssname s 1) (ssname s -1))") == "(PICKSET T nil nil)");
    CHECK(result("(setq s (ssadd (entlast))) (ssmemb (entlast) s)") == "<Entity name: 2a>");
    CHECK(result("(setq s (ssadd (entlast))) (ssdel (entlast) s) s") == "<Selection set: 0>");
    CHECK(result("(ssname nil 0)") == "; bad argument type: lselsetp nil");
    CHECK(result("(ssget \"Q\")") == "; bad SSGET mode string");
    CHECK(result("(ssget \"W\" '(0 0))") == "; too few arguments");
    CHECK(result("(tblsearch \"WALLS\" \"0\")") == "; bad table name: WALLS");
    CHECK(result("(entget 5)") == "; bad argument type: lentityp 5");
}

TEST_CASE("(entsel) and (ssget) ask the user", "[lisp]") {
    Prepared host;
    host.answers = {Pointed{ObjectName{7}, Point{1.0, 2.0, 0.0}}, Answer{}, std::vector{ObjectName{7}, ObjectName{9}}};
    CHECK(result("(entsel \"Wall: \")", host) == "(<Entity name: 7> (1.0 2.0 0.0))");
    CHECK(host.asked.back().prompt == "Wall: ");
    CHECK(result("(entsel)", host) == "nil");
    (void)result("(ssget \":S\" '((0 . \"LINE\")))", host);
    CHECK(host.asked.back().kind == Question::Kind::Objects);
    CHECK(host.asked.back().oneObject);
}

TEST_CASE("Names of files are taken apart, and files looked after", "[lisp]") {
    CHECK(result(R"((vl-filename-base "C:\\a.b\\plan.dwg"))") == "\"plan\"");
    CHECK(result(R"((vl-filename-extension "C:\\a.b\\plan"))") == "nil");
    CHECK(result(R"((vl-filename-directory "C:\\a\\plan.dwg"))") == R"("C:\\a")");
    CHECK(result(R"((vl-filename-directory "C:\\plan.dwg"))") == R"("C:\\")");
    CHECK(result(R"((vl-filename-directory "plan.dwg"))") == "\"\"");
    CHECK(result(R"((getfiled "Save" "" "csv" 1))") == R"("C:\\new.csv")");
    CHECK(result(R"((getfiled "Open" "" "csv" 0))") == "nil");
    CHECK(result(R"((list (getenv "HERE") (getenv "THERE")))") == "(\"yes\" nil)");
    CHECK(result(R"((vl-file-size "no such file"))") == "nil");
    const auto folder = std::filesystem::temp_directory_path() / "pongocad-lisp-files";
    std::filesystem::remove_all(folder);
    const auto at = folder.generic_string();
    const auto told = result("(setq d \"" + at + "\") (list (vl-mkdir d) (progn (setq f (open (strcat d \"/a.txt\") \"w\")) (princ \"abc\" f) (close f))"
        " (vl-file-copy (strcat d \"/a.txt\") (strcat d \"/b.csv\")) (vl-file-copy (strcat d \"/a.txt\") (strcat d \"/b.csv\"))"
        " (vl-file-rename (strcat d \"/b.csv\") (strcat d \"/c.csv\")) (vl-directory-files d \"*.CSV\" 1) (vl-directory-files d nil 1)"
        " (vl-file-size (strcat d \"/a.txt\")) (vl-file-delete (strcat d \"/a.txt\")) (vl-file-directory-p d))");
    CHECK(told == "(T nil 3 nil T (\"c.csv\") (\"a.txt\" \"c.csv\") 3 T T)");
    std::filesystem::remove_all(folder);
}

TEST_CASE("Smaller functions that programs for offices use", "[lisp]") {
    CHECK(result(R"((acad_strlsort '("b" "C" "a")))") == R"(("a" "b" "C"))");
    CHECK(result("(vl-sort-i '(30 10 20 10) '<)") == "(1 3 2 0)");
    CHECK(result("(length (vl-sort-i '(3 1 2 1) '(lambda (a b) T)))") == "4");
    CHECK(result("(list (vl-list-length '(1 2)) (vl-list-length nil) (vl-list-length '(1 . 2)))") == "(2 0 nil)");
    CHECK(result(R"((vl-string-elt "abc" 1))") == "98");
    CHECK(result(R"((list (snvalid "Walls") (snvalid "a*b") (snvalid "")))") == "(T nil nil)");
    CHECK(result(R"((cvunit 1 "inch" "mm"))") == "25.4");
    CHECK(result(R"((cvunit 1 "inch" "degree"))") == "nil");
    CHECK(result("(dictsearch (namedobjdict) \"ACAD_GROUP\")") == "nil");
    CHECK(result("(vlax-curve-getstartpoint 5)") == "; bad argument type: VLA-OBJECT 5");
}
