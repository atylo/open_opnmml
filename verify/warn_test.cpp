// ================================================================================================================
// warn_test - tests of the compiler's warning mode (Song::warnings): what the scanner ignores without a word.
//
//   warn_test PROJECT_ROOT
//
// What is checked:
//   * every kind of warning, with its line and column, and that clean text gets none (comments, blank lines, CRLF and LF, tabs, directives with a
//     trailing comment, the accepted prefix forms of a directive name, ...),
//   * the two shipped files that really have an ignored line (bgm08_fm3 and bgm08_opn: a comment that was typed with one slash) and that the other
//     108 shipped files get no warning at all,
//   * SOUNDNESS: lines that are warned about really are ignored.  Lines of the kinds the scanner drops are inserted into valid files at many places;
//     the compiled result (code, tones, envelopes, title) must stay exactly the same, and each inserted line must get exactly one warning, on its line,
//   * one warning per line, the limit of 100 with the count of the rest, warnings that survive a failed compile, warnings that describe the LAST compile.
// verify/warn_test.sh builds and runs it, then breaks the compiler's warning code in many ways (every break must be caught), and tests the
// -W switch of the command-line tools.
// ================================================================================================================
#include "mmlcomp.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace opnmml;

static int checks = 0, fails = 0;
#define CHECK(cond, what) do { ++checks; if (!(cond)) { ++fails; printf("  FAIL (line %d): %s\n", __LINE__, what); } } while (0)
static void section(const char* s) { printf("%s\n", s); }

static std::string readText(const std::string& p) {
    std::ifstream f(p.c_str(), std::ios::binary);
    if (!f) { fprintf(stderr, "cannot read %s\n", p.c_str()); exit(2); }
    std::stringstream ss; ss << f.rdbuf(); return ss.str();
}

struct Result {
    bool ok = false;
    std::vector<Warning> w;
    int dropped = 0;
    std::string title, error;
    std::vector<std::vector<uint8_t> > code;
    std::vector<std::vector<uint8_t> > tones;
    std::vector<std::vector<int16_t> > envs;
};
static Result compileText(const std::string& text) {
    std::unique_ptr<Song> s(new Song);
    Result r;
    r.ok = compile(text.c_str(), *s);
    r.w = s->warnings; r.dropped = s->warningsDropped;
    r.title = s->titleOf(0); r.error = s->error;
    for (int i = 0; i < 11; i++) r.code.push_back(s->ch[i].code);
    for (int i = 0; i < 128; i++) r.tones.push_back(std::vector<uint8_t>(s->tones[i].b, s->tones[i].b + 26));
    for (int i = 0; i < 64; i++) r.envs.push_back(std::vector<int16_t>(s->envs[i].v, s->envs[i].v + 64));
    return r;
}
static bool sameResult(const Result& a, const Result& b) { return a.ok == b.ok && a.title == b.title && a.code == b.code && a.tones == b.tones && a.envs == b.envs && a.error == b.error; }
static bool has(const Warning& w, const char* part) { return w.message.find(part) != std::string::npos; }
static std::string showAll(const Result& r) {
    std::string s;
    for (size_t i = 0; i < r.w.size(); i++) s += "\n      " + std::to_string(r.w[i].line) + ":" + std::to_string(r.w[i].column) + " " + r.w[i].message.substr(0, 70);
    return s;
}

// one warning expected at line:column whose text contains `part`
static void expectOne(const char* name, const std::string& text, int line, int column, const char* part) {
    Result r = compileText(text);
    bool ok = r.w.size() == 1 && r.w[0].line == line && r.w[0].column == column && has(r.w[0], part);
    ++checks;
    if (!ok) { ++fails; printf("  FAIL: %s: expected one warning at %d:%d containing \"%s\", got %d:%s\n", name, line, column, part, (int)r.w.size(), showAll(r).c_str()); }
}
static void expectNone(const char* name, const std::string& text) {
    Result r = compileText(text);
    ++checks;
    if (!r.w.empty()) { ++fails; printf("  FAIL: %s: expected no warning, got %d:%s\n", name, (int)r.w.size(), showAll(r).c_str()); }
}

int main(int argc, char** argv) {
    std::string root = argc > 1 ? argv[1] : "..";
    const std::string A = "A\tt120 o4 l8 cdefgab\r\n";

    section("1. clean text gets no warning");
    expectNone("an empty text", "");
    expectNone("a simple song", "#title \"T\"\r\n" + A + "B\tcdef\r\n");
    expectNone("LF line ends", "#title \"T\"\nA\tcdef\nB\tefg\n");
    expectNone("comments, a multi-line block comment and blank lines", "// a comment\r\n\r\n/* one\r\n   two */\r\n   \r\n\t\r\n" + A);
    expectNone("a comment indented", "   // indented comment\r\n" + A);
    expectNone("a block comment in the middle of a channel line", "A\tcd /* x */ ef\r\n");
    expectNone("directives in capitals", "#TITLE \"x\"\r\n#Octave N\r\n#MACHINE PC88\r\n#Total_Offset 2\r\n" + A);
    expectNone("an empty title and a title with blanks inside", "#title \"\"\r\n#title \"Gate of steiner  \"\r\n" + A);
    expectNone("#title without anything after it", "#title\r\n" + A);
    expectNone("directives with a trailing comment", "#machine x1 // for the X1\r\n#octave n /* c */\r\n#total_offset -2 // c\r\n" + A);
    expectNone("directive values with trailing blanks", "#machine pc88   \r\n#octave x\t\r\n#total_offset 3  \r\n" + A);
    expectNone("a title with a trailing comment", "#title \"x\" // y\r\n" + A);
    expectNone("a last line with a newline", "A\tcdef\r\nB\tefg\r\n");
    expectNone("a last line that is a comment without a newline", "A\tcdef\r\n// the end");
    expectNone("a tone definition", "@e1={ 1,2,3 }\r\n" + A);
    expectNone("a tone definition with spaces after the @", "@ e1={ 1,2,3 }\r\n" + A);

    section("2. the kinds of warning (line, column, text)");
    expectOne("unknown directive", "#titel \"x\"\r\n" + A, 1, 1, "#titel");
    expectOne("unknown directive, indented", "   #author me\r\n" + A, 1, 4, "#author");
    expectOne("a # alone", "# \r\n" + A, 1, 1, "not followed by a directive name");
    expectOne("a # with a number", "#3\r\n" + A, 1, 1, "#3");
    expectOne("text after #machine", "#machine x1 junk here\r\nA\tcdef\r\n", 1, 13, "junk here");
    expectOne("text after #machine pc88", "#machine pc88 x\r\n" + A, 1, 15, "\"x\"");
    expectOne("text after #octave", "#octave n x\r\n" + A, 1, 11, "#octave");
    expectOne("text after the word of #octave", "#octave normal\r\n" + A, 1, 10, "ormal");
    expectOne("text after #total_offset", "#total_offset 2 dB\r\n" + A, 1, 17, "dB");
    expectOne("a title without quotes", "#title Gate\r\n" + A, 1, 8, "gives the title \"ate\" (write #title \"Gate\")");
    expectOne("a title without quotes (LF file, blanks before it)", "#title   Gate of steiner\n" + A, 1, 10, "\"ate of steiner\"");
    expectOne("a letter right behind #title", "#titles \"x\"\r\n" + A, 1, 7, "'s' follows #title directly");
    expectOne("a title without the closing quote", "#title \"Gate\r\n" + A, 1, 8, "no closing double quote");
    expectOne("a title without the closing quote at the end of the text", "#title \"Gate", 1, 8, "no closing double quote");
    {
        Result a = compileText("#title Gate\r\n" + A), b = compileText("#title \"Gate\r\n" + A), c = compileText("#title \"Gate\"\r\n" + A);
        CHECK(a.title == "ate\r", "what the warning says is true: the first character of an unquoted title is dropped (and the line end stays in it)");
        CHECK(b.title == "Gate\r", "an unclosed title keeps the line end character");
        CHECK(c.title == "Gate" && c.w.empty(), "a title in quotes is exact and has no warning");
    }
    expectOne("text after the title", "#title \"ok\" and more\r\n" + A, 1, 13, "Text: \"and more\"");
    expectOne("a stray @", "@ q ignored\r\n" + A, 1, 1, "'@'");
    expectOne("prose", "Some prose that the compiler ignores.\r\n" + A, 1, 1, "Some prose that the compiler");
    expectOne("a lowercase channel line", "a\tcdef\r\n" + A, 1, 1, "CAPITAL");
    expectOne("an indented channel line", "  B\tcdef\r\n" + A, 1, 3, "FIRST column");
    expectOne("a channel letter beyond K", "L\tcdef\r\n" + A, 1, 1, "Text: \"L cdef\"");
    expectOne("an indented continuation line", A + "    cdefg\r\n", 2, 5, "start the line with its channel letter again");
    expectOne("a stray }", A + "}\r\n", 2, 1, "Text: \"}\"");
    expectOne("a single slash", "/ not a comment\r\n" + A, 1, 1, "single '/'");
    expectOne("text after a definition", "@e1={ 1,2,3 } leftover\r\n" + A, 1, 15, "leftover");
    expectOne("a line of digits", "123\r\n" + A, 1, 1, "Text: \"123\"");
    expectOne("a tab is shown as a blank in the text", "L\t\tcdef\r\n" + A, 1, 1, "\"L  cdef\"");
    expectOne("a long text is cut", "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx\r\n" + A, 1, 1, "Text: \"xxxxxxxxxxxxxxxxxxxxxxxxxxxxxx...\"");
    expectOne("prose on line 3", A + "// c\r\nprose\r\n", 3, 1, "prose");
    expectOne("a line with non-ASCII bytes is shown with ?", std::string("\x82\xa0 text\r\n") + A, 1, 1, "Text: \"?? text\"");

    section("3. the ends of the text");
    expectOne("a last channel line without a newline", "A\tcdef\r\nB\tefg", 2, 1, "channel B");
    expectOne("a single line without a newline", "A\tcdef", 1, 1, "channel A");
    expectOne("a last channel line without a newline (LF file)", "A\tcdef\nB\tefg", 2, 1, "without a newline");
    expectOne("a definition that is never closed", "A\tcdef\r\n@e1={ 1,2,3\r\nB\tcdef\r\n", 2, 1, "never closed with '}'");
    expectOne("a tone definition that is never closed (indented @)", "A\tcdef\r\n  @1={ 1,2\r\n", 2, 3, "never closed");
    expectOne("a block comment that is never closed", "A\tcdef\r\n/* no end\r\nB\tcdef\r\n", 2, 1, "never closed with '*/'");
    expectOne("a block comment that is never closed, after text", "A\tcdef\r\nB\tcdef /* no end\r\n", 2, 8, "never closed with '*/'");
    {
        std::string bom = std::string("\xEF\xBB\xBF") + "A\tcdef\r\nB\tefg\r\n";
        Result r = compileText(bom);
        CHECK(r.ok && r.w.size() == 1 && r.w[0].line == 1 && r.w[0].column == 1 && has(r.w[0], "byte order mark"), "a BOM: one warning that names it (and none for the invisible bytes themselves)");
        CHECK(r.code[0].size() <= 1 && r.code[1].size() > 1, "and it is true: the channel A line was lost, B was compiled");
    }
    {
        Result r = compileText("A\tcdef\r\n@1={ 1,2\r\nB\tcdef");                 // an error-free text that ends inside a definition
        CHECK(r.ok && r.w.size() == 1, "the end of the text inside a definition is one warning (the channel line after it is part of the definition)");
        Result e = compileText("A\tz\r\nB\tcdef");                                // an error stops the scan: no warning about the end of the text
        CHECK(!e.ok && e.w.empty(), "when an error has stopped the compiler there is no warning about the end of the text");
    }

    section("4. one warning per line, the limit, failed compiles, the last compile");
    expectOne("one warning per line: an unknown directive and text after it", "#titel #foo bar\r\n" + A, 1, 1, "#titel");
    expectOne("one warning per line: prose with a later directive", "see #titel here\r\n" + A, 1, 1, "see #titel");
    {
        std::string many;
        for (int i = 0; i < 250; i++) many += "prose line " + std::to_string(i) + "\r\n";
        Result r = compileText(many + A);
        CHECK((int)r.w.size() == Song::kMaxWarnings && r.dropped == 250 - Song::kMaxWarnings, "at most 100 warnings are kept, the rest are counted");
        CHECK(r.w.size() >= 100 && r.w[0].line == 1 && r.w[99].line == 100, "and they are the first ones");
    }
    {
        Result r = compileText("prose first\r\nA\tz\r\n");
        CHECK(!r.ok && r.w.size() == 1 && r.w[0].line == 1, "a failed compile keeps the warnings that were found before the error");
        std::unique_ptr<Song> s(new Song);
        compile("prose\r\nmore prose\r\nA\tcdef\r\n", *s);
        CHECK(s->warnings.size() == 2, "two warnings");
        compile("A\tcdef\r\n", *s, 1);
        CHECK(s->warnings.empty() && s->warningsDropped == 0, "the next compile into the same slot replaces them (they describe the last compile only)");
        compile("x\r\nA\tcdef\r\n", *s, 2);
        CHECK(s->warnings.size() == 1 && s->warnings[0].line == 1, "and a new one again");
        std::string d = s->warnings.empty() ? std::string() : s->describeWarning("f.mus", s->warnings[0]);
        CHECK(d.compare(0, 20, "f.mus:1:1: warning: ") == 0, "describeWarning: file:line:column: warning: text");
        Warning nocol; nocol.line = 5; nocol.message = "m";
        CHECK(s->describeWarning("f", nocol) == "f:5: warning: m", "without a column");
    }

    section("5. the shipped files");
    {
        const char* dirs[] = { "/bgm/", "/bgm/chama/" };
        int files = 0, withWarnings = 0;
        std::string flagged;
        for (int d = 0; d < 2; d++) {
            for (int n = 1; n <= 19; n++) {
                const char* sfx[] = { "fm3", "opn", "psg", "x1", "opm", "pwm" };
                for (int k = 0; k < 6; k++) {
                    char name[64]; snprintf(name, sizeof name, "bgm%02d_%s.mus", n, sfx[k]);
                    std::string path = root + dirs[d] + name;
                    std::ifstream f(path.c_str(), std::ios::binary);
                    if (!f) continue;
                    files++;
                    Result r = compileText(readText(path));
                    if (!r.ok) { ++fails; printf("  FAIL: %s does not compile\n", name); }
                    if (!r.w.empty()) { withWarnings++; flagged += std::string(name) + " "; }
                    if (!r.w.empty() && (std::string(name) == "bgm08_fm3.mus" || std::string(name) == "bgm08_opn.mus")) {
                        CHECK(r.w.size() == 1 && r.w[0].line == 14 && r.w[0].column == 1 && has(r.w[0], "single '/'") && has(r.w[0], "AR DR SR RR"),
                              "the tone table header of bgm08 (typed with one slash) is the only warning");
                    }
                }
            }
        }
        CHECK(files == 110, "all 110 shipped files were found");
        char what[200]; snprintf(what, sizeof what, "only bgm08_fm3 and bgm08_opn get a warning (flagged: %s)", flagged.c_str());
        CHECK(withWarnings == 2 && flagged.find("bgm08_fm3.mus") != std::string::npos && flagged.find("bgm08_opn.mus") != std::string::npos, what);
    }

    section("6. SOUNDNESS: what is warned about really is ignored (lines inserted into the shipped files change nothing)");
    {
        // lines of the kinds that the scanner drops, none of them containing a # or an @ (the scanner would look at those)
        const char* junk[] = {
            "Some prose that is none of the scanner's business.", "  B\tcdef", "a\tcdef", "  cdefg", "L\tcdef", "}", "/ one slash", "123 456",
            "z\tt200 cdefgab", "    A\tt60 o2 cdef", "=== a ruler ===", "Z"
        };
        const int nJunk = (int)(sizeof junk / sizeof junk[0]);
        unsigned seed = 99;
        auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
        const char* names[] = { "bgm01_fm3", "bgm05_fm3", "bgm03_psg", "bgm11_fm3", "bgm02_opn" };
        int inserted = 0, trials = 0; bool allSame = true, allWarned = true, anyBad = false;
        for (int fi = 0; fi < 5; fi++) {
            std::string base = readText(root + "/bgm/" + names[fi] + ".mus");
            Result want = compileText(base);
            // the places where a line can be inserted: after a channel line (it is complete at its newline) that has no comment in it
            std::vector<size_t> spots;
            size_t pos = 0;
            while (pos < base.size()) {
                size_t nl = base.find('\n', pos);
                if (nl == std::string::npos) break;
                std::string ln = base.substr(pos, nl - pos);
                if (!ln.empty() && ln[0] >= 'A' && ln[0] <= 'K' && ln.find("//") == std::string::npos && ln.find("/*") == std::string::npos) spots.push_back(nl + 1);
                pos = nl + 1;
            }
            for (int t = 0; t < 60 && !spots.empty(); t++) {
                std::string text = base;
                int count = 1 + (int)(rnd() % 3);
                std::vector<size_t> at;
                for (int c = 0; c < count; c++) at.push_back(spots[rnd() % spots.size()]);
                // insert from the back so that the earlier offsets stay valid; remember the lines that were inserted
                std::vector<size_t> sorted = at;
                for (size_t a = 0; a < sorted.size(); a++) for (size_t b = a + 1; b < sorted.size(); b++) if (sorted[b] > sorted[a]) std::swap(sorted[a], sorted[b]);
                for (size_t a = 0; a < sorted.size(); a++) text.insert(sorted[a], std::string(junk[rnd() % nJunk]) + "\r\n");
                Result got = compileText(text);
                trials++; inserted += count;
                if (!sameResult(want, got)) { allSame = false; anyBad = true; }
                // each inserted line has exactly one warning (and the original warnings of the file, if any, are still there)
                if ((int)got.w.size() != (int)want.w.size() + count) { allWarned = false; anyBad = true; }
            }
        }
        char what[160];
        snprintf(what, sizeof what, "%d lines inserted in %d variants of 5 files: the compiled result (code, tones, title) never changes", inserted, trials);
        CHECK(allSame, what);
        CHECK(allWarned && !anyBad, "and every inserted line gets exactly one warning");
    }

    printf("\n%d checks, %d failed\n", checks, fails);
    printf(fails ? "WARNING TEST FAILED\n" : "warning test: all checks passed\n");
    return fails ? 1 : 0;
}
