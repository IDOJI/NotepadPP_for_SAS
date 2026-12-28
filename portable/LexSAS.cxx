// Scintilla source code edit control
/** @file LexSAS.cxx
 ** Lexer for SAS
 **/
// Modified 2026-12-01 for Notepad++ for SAS: track SAS quoted literals across incremental styling.
// Author: Luke Rasmussen (luke.rasmussen@gmail.com)
//
// The License.txt file describes the conditions under which this software may
// be distributed.
//
// Developed as part of the StatTag project at Northwestern University Feinberg
// School of Medicine with funding from Northwestern University Clinical and
// Translational Sciences Institute through CTSA grant UL1TR001422.  This work
// has not been reviewed or endorsed by NCATS or the NIH.

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <assert.h>
#include <ctype.h>

#include <algorithm>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "ILexer.h"
#include "Scintilla.h"
#include "SciLexer.h"

#include "WordList.h"
#include "LexAccessor.h"
#include "Accessor.h"
#include "StyleContext.h"
#include "CharacterSet.h"
#include "LexerModule.h"
#include "sas_heading.h"

using namespace Lexilla;

enum class FormatContext { Other, AfterProc, InFormat };
enum class LetContext { Other, Name, Value };
enum class MacroCall { None, User, BuiltIn };
enum class MacroArgument { First, Other, CaptionName, CaptionValue, Group, CaptionGroup };
constexpr int NrstrContinues = 0x40;
constexpr int MacroContextContinues = std::numeric_limits<int>::min();
constexpr int SectionBorder = -1;
constexpr int PlainBlockComment = -2;

static bool IsCaptionText(MacroArgument argument) {
    return argument == MacroArgument::CaptionValue || argument == MacroArgument::CaptionGroup;
}

static bool MacroNameStart(int ch) {
    return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_';
}

static bool MacroNameChar(int ch) {
    return MacroNameStart(ch) || IsADigit(ch);
}

static Sci_Position CommentStart(Accessor &styler, Sci_Position line) {
    Sci_Position start = styler.LineStart(line);
    if (start == 0 && styler.Match(0, "\xef\xbb\xbf")) start += 3;
    const Sci_Position end = styler.LineEnd(line);
    while (start < end && horizontal_space(styler.SafeGetCharAt(start))) ++start;
    return start;
}

static int BannerComment(Accessor &styler, Sci_Position line) {
    if (line < 0 || styler.LineStart(line) >= styler.Length()) return 0;
    const Sci_Position start = CommentStart(styler, line);
    const Sci_Position end = styler.LineEnd(line);
    if (!styler.Match(start, "/*")) return 0;

    const std::string text = styler.GetRange(start, end);
    const char *body = text.data();
    size_t length = text.size();
    if (!sas_block_comment_body(&body, &length)) return 0;
    if (length >= 3 && body[0] == '=' &&
        std::string_view(body, length).find_first_not_of('=') == std::string_view::npos)
        return SectionBorder;
    const size_t level = sas_hash_level(body, length);
    return level && level < length ? static_cast<int>(level) : PlainBlockComment;
}

static bool IsSectionStyle(int style) {
    return style >= SCE_SAS_SECTION_HEADING && style <= SCE_SAS_SECTION_HEADING_6;
}

static bool IsStatementBanner(Accessor &styler, Sci_Position line) {
    const Sci_Position start = CommentStart(styler, line);
    if (styler.SafeGetCharAt(start) != '*' || styler.LineStart(line + 2) >= styler.Length()) return false;
    const std::string upper = styler.GetRange(start, styler.LineEnd(line));
    if (!sas_statement_banner_border(upper.data(), upper.size(), SAS_MIN_BANNER_EQUALS, 0)) return false;

    const std::string middle = styler.GetRange(CommentStart(styler, line + 1), styler.LineEnd(line + 1));
    const char *title = middle.data();
    size_t titleLength = middle.size();
    if (!sas_statement_comment_title(&title, &titleLength, 1, 1, 0)) return false;

    const std::string lower = styler.GetRange(CommentStart(styler, line + 2), styler.LineEnd(line + 2));
    return sas_statement_banner_border(lower.data(), lower.size(), SAS_MIN_BANNER_EQUALS, 1);
}

static int BannerStyle(Accessor &styler, Sci_Position line, Sci_Position &informationEnd) {
    if (line <= informationEnd) return SCE_SAS_PROJECT_INFORMATION;
    const int section = BannerComment(styler, line);
    if (section > 0) return SCE_SAS_SECTION_HEADING + section - 1;
    if (section != SectionBorder) return SCE_SAS_DEFAULT;

    const int next = BannerComment(styler, line + 1);
    if (next > 0 && BannerComment(styler, line + 2) == SectionBorder)
        return SCE_SAS_SECTION_HEADING + next - 1;

    const int previous = BannerComment(styler, line - 1);
    // Only accept a lower border if the upper one was lexed as SAS, not as
    // text inside a multiline comment, quotation, or inline data record.
    if (previous > 0 && BannerComment(styler, line - 2) == SectionBorder &&
        IsSectionStyle(styler.BufferStyleAt(CommentStart(styler, line - 2))))
        return SCE_SAS_SECTION_HEADING + previous - 1;

    if (next == PlainBlockComment && BannerComment(styler, line + 2) == PlainBlockComment) {
        Sci_Position bottom = line + 3;
        int kind = BannerComment(styler, bottom);
        while (kind == PlainBlockComment) kind = BannerComment(styler, ++bottom);
        if (kind == SectionBorder) {
            // A shared border belongs to the explicit section heading.
            const bool startsHeading = BannerComment(styler, bottom + 1) > 0 &&
                BannerComment(styler, bottom + 2) == SectionBorder;
            informationEnd = bottom - startsHeading;
            return SCE_SAS_PROJECT_INFORMATION;
        }
    }
    return SCE_SAS_DEFAULT;
}

static bool IsBannerNeighbour(Accessor &styler, Sci_Position line) {
    const Sci_Position start = styler.LineStart(line);
    if (start >= styler.Length()) return false;
    const int style = styler.StyleAt(start);
    return IsSectionStyle(style) || style == SCE_SAS_PROJECT_INFORMATION || BannerComment(styler, line) != 0;
}

static Sci_Position SASEndWithSectionBorders(Accessor &styler, Sci_Position end) {
    return styler.LineStart(styler.GetLine(end - 1) + 3);
}

static Sci_PositionU MacroReferenceEnd(const StyleContext &sc, Accessor &styler) {
    // An indirect reference can begin with several ampersands. Only the first
    // dot terminates the name; a second dot is literal (for example, &lib..data).
    Sci_PositionU end = sc.currentPos + 1;
    while (styler.SafeGetCharAt(end) == '&') ++end;
    if (!MacroNameStart(styler.SafeGetCharAt(end))) return sc.currentPos;
    do { ++end; } while (MacroNameChar(styler.SafeGetCharAt(end)));
    return end + (styler.SafeGetCharAt(end) == '.');
}

// An unquoted %LET value is text, not a DATA step expression.
static bool LetTextBoundary(StyleContext &sc) {
    return IsASpace(sc.ch) || sc.ch == ';' || sc.ch == '&' || sc.ch == '%' ||
        sc.ch == '\'' || sc.ch == '"' || sc.Match('/', '*');
}

static bool CodeFollows(Accessor &styler, Sci_Position pos, char expected) {
    const Sci_Position end = styler.Length();
    while (pos < end) {
        if (IsASpace(styler.SafeGetCharAt(pos))) {
            ++pos;
        } else if (styler.Match(pos, "/*")) {
            pos += 2;
            while (pos < end && !styler.Match(pos, "*/")) ++pos;
            pos += 2;
        } else if (styler.Match(pos, "%*")) {
            pos += 2;
            while (pos < end && styler.SafeGetCharAt(pos) != ';') ++pos;
            ++pos;
        } else {
            return styler.SafeGetCharAt(pos) == expected;
        }
    }
    return false;
}

// Apostrophes and quotation marks in inline records are data, not SAS literals.
static int InlineDataDelimiter(StyleContext &sc, Accessor &styler) {
    for (const char *keyword : {"datalines", "cards", "parmcards"}) {
        if (!sc.MatchIgnoreCase(keyword)) continue;
        Sci_PositionU p = sc.currentPos + strlen(keyword);
        int count = 1;
        if (styler.SafeGetCharAt(p) == '4') { ++p; count = 4; }
        while (IsASpaceOrTab(styler.SafeGetCharAt(p))) ++p;
        if (styler.SafeGetCharAt(p) == ';') return count;
    }
    return 0;
}

static bool EndsInlineData(StyleContext &sc, Accessor &styler, int count) {
    Sci_Position p = static_cast<Sci_Position>(sc.currentPos);
    while (p < sc.lineEnd && IsASpaceOrTab(styler.SafeGetCharAt(p))) ++p;
    for (int i = 0; i < count; ++i) {
        if (styler.SafeGetCharAt(p++) != ';') return false;
    }
    while (p < sc.lineEnd && IsASpaceOrTab(styler.SafeGetCharAt(p))) ++p;
    return p == sc.lineEnd;
}

static void ColouriseSASDoc(Sci_PositionU startPos, Sci_Position length, int initStyle, WordList *keywordlists[],
    Accessor &styler) {

    WordList &keywords = *keywordlists[0];
    WordList &blockKeywords = *keywordlists[1];
    WordList &functionKeywords = *keywordlists[2];
    WordList &statements = *keywordlists[3];

    CharacterSet setCouldBePostOp(CharacterSet::setNone, "+-");
    CharacterSet setWordStart(CharacterSet::setAlpha, "_", 0x80, true);
    CharacterSet setWord(CharacterSet::setAlphaNum, "._", 0x80, true);

    // Revisit the whole adjacent comment run so editing a border or an interior
    // line removes stale fills and recognises newly completed information blocks.
    Sci_Position endLine = styler.GetLine(startPos + length - 1) + 3;
    while (IsBannerNeighbour(styler, endLine)) ++endLine;
    const Sci_Position end = styler.LineStart(endLine);
    Sci_Position firstLine = std::max<Sci_Position>(0, styler.GetLine(startPos) - 2);
    while (firstLine && IsBannerNeighbour(styler, firstLine - 1)) --firstLine;
    // Replay multiline macro calls and headers to recover their argument context.
    while (firstLine && (styler.GetLineState(firstLine - 1) & (NrstrContinues | MacroContextContinues))) --firstLine;
    const Sci_PositionU lineStart = styler.LineStart(firstLine);
    length = end - lineStart;
    startPos = lineStart;
    initStyle = startPos ? styler.StyleAt(startPos - 1) : SCE_SAS_DEFAULT;
    const int previous = firstLine ? styler.GetLineState(firstLine - 1) : 0;
    int quote = previous & 0x3f;
    bool macroCondition = (previous & 0x80) != 0;
    int dataDelimiter = (previous >> 8) & 7;
    bool statementStart = !(previous & 0x800);
    auto formatContext = static_cast<FormatContext>((previous >> 12) & 3);
    auto letContext = static_cast<LetContext>((previous >> 14) & 3);
    bool letCallPending = (previous & 0x10000) != 0;
    int letCallDepth = (previous >> 17) & 0x3fff;
    bool inMacroHeader = false;
    bool macroIdentifierExpected = false;
    MacroCall pendingCall = MacroCall::None;
    std::vector<MacroArgument> macroArguments;
    Sci_PositionU macroHeaderDepth = 0;
    Sci_PositionU nrstrDepth = 0;
    Sci_PositionU referenceEnd = 0;
    Sci_Position informationEnd = -1;
    Sci_Position statementBannerEnd = -1;
    StyleContext sc(startPos, length, initStyle, styler);
    bool lineHasNonCommentChar = false;
    bool identifierAtStatementStart = false;
    for (; sc.More(); sc.Forward()) {
        if (sc.atLineStart) {
            lineHasNonCommentChar = false;
            if (IsSectionStyle(sc.state) || sc.state == SCE_SAS_PROJECT_INFORMATION)
                sc.SetState(SCE_SAS_DEFAULT);
            if (dataDelimiter) {
                if (EndsInlineData(sc, styler, dataDelimiter)) dataDelimiter = 0;
                sc.SetState(SCE_SAS_DEFAULT);
                while (sc.More() && !sc.atLineEnd) sc.Forward();
                if (sc.atLineEnd) styler.SetLineState(sc.currentLine, dataDelimiter << 8);
                statementStart = true;
                continue;
            }
            if (sc.state == SCE_SAS_DEFAULT && !nrstrDepth) {
                // Keep one style through indentation, trailing whitespace and the line ending.
                if (sc.currentLine > statementBannerEnd && statementStart && !inMacroHeader &&
                    macroArguments.empty() && IsStatementBanner(styler, sc.currentLine))
                    statementBannerEnd = sc.currentLine + 2;
                const int style = sc.currentLine <= statementBannerEnd ? SCE_SAS_SECTION_HEADING :
                    BannerStyle(styler, sc.currentLine, informationEnd);
                if (style != SCE_SAS_DEFAULT) sc.SetState(style);
            }
        }

        if (nrstrDepth) {
            if (sc.ch == ')' && --nrstrDepth == 0) {
                sc.SetState(SCE_SAS_DEFAULT);
            } else {
                if (sc.state != SCE_SAS_IDENTIFIER) sc.SetState(SCE_SAS_IDENTIFIER);
                if (sc.ch == '(') ++nrstrDepth;
                if (sc.ch == '%' && (sc.chNext == '(' || sc.chNext == ')' ||
                    sc.chNext == '\'' || sc.chNext == '"')) sc.Forward();
                if (sc.atLineEnd) styler.SetLineState(sc.currentLine, NrstrContinues);
                continue;
            }
        }

        if (sc.state == SCE_SAS_MACRO_REFERENCE && sc.currentPos == referenceEnd)
            sc.SetState(quote ? SCE_SAS_STRING : SCE_SAS_DEFAULT);

        // Determine if the current state should terminate.
        switch (sc.state) {
            case SCE_SAS_OPERATOR:
                sc.SetState(SCE_SAS_DEFAULT);
                break;
            case SCE_SAS_NUMBER:
                // We accept almost anything because of hex. and number suffixes
                if (!setWord.Contains(sc.ch)) {
                    sc.SetState(SCE_SAS_DEFAULT);
                }
                break;
            case SCE_SAS_MACRO:
              if (!setWord.Contains(sc.ch) || (sc.ch == '.')) {
                char s[1000];
                sc.GetCurrentLowered(s, sizeof(s));
                const std::string_view word(s);
                if (word == "%nrstr" && sc.ch == '(') nrstrDepth = 1;
                if (word == "%macro" && letContext == LetContext::Other && !inMacroHeader) {
                    inMacroHeader = true;
                    macroIdentifierExpected = true;
                }
                if (word == "%if" && letContext == LetContext::Other) macroCondition = true;
                else if (word == "%then") macroCondition = false;
                if (letContext == LetContext::Other && word == "%let") {
                    letContext = LetContext::Name;
                } else if (letContext == LetContext::Value && !letCallDepth) {
                    letCallPending = CodeFollows(styler, sc.currentPos, '(');
                }
                const bool command = keywords.InList(s) || statements.InList(s) || word == "%inc";
                const bool function = functionKeywords.InList(s);
                const bool block = blockKeywords.InList(s);
                pendingCall = command || function || block || inMacroHeader ? MacroCall::BuiltIn : MacroCall::User;
                if (command) {
                  sc.ChangeState(SCE_SAS_MACRO_KEYWORD);
                }
                else if (function) {
                  sc.ChangeState(SCE_SAS_MACRO_FUNCTION);
                }
                else if (block) {
                  sc.ChangeState(SCE_SAS_BLOCK_KEYWORD);
                }
                sc.SetState(SCE_SAS_DEFAULT);
              }
              break;
            case SCE_SAS_IDENTIFIER:
                if (letContext == LetContext::Value && !letCallDepth) {
                    if (LetTextBoundary(sc)) sc.SetState(SCE_SAS_DEFAULT);
                    break;
                }
                if (!setWord.Contains(sc.ch) || (sc.ch == '.')) {
                    if (!macroArguments.empty() && IsCaptionText(macroArguments.back())) {
                        sc.SetState(SCE_SAS_DEFAULT);
                        break;
                    }
                    if (macroIdentifierExpected) {
                        // A macro name or formal parameter can be a SAS keyword.
                        macroIdentifierExpected = false;
                        sc.SetState(SCE_SAS_DEFAULT);
                        break;
                    }
                    char s[1000];
                    sc.GetCurrentLowered(s, sizeof(s));
                    const std::string_view word(s);
                    if (!macroArguments.empty() && macroArguments.back() == MacroArgument::First) {
                        // Keyword arguments use the identifier style, including names such as BY and X.
                        const bool named = CodeFollows(styler, sc.currentPos, '=');
                        const bool caption = named && (word == "name" || word == "title" || word == "label");
                        macroArguments.back() = caption ? MacroArgument::CaptionName : MacroArgument::Other;
                        if (named) {
                            sc.SetState(SCE_SAS_DEFAULT);
                            break;
                        }
                    }
                    const bool formatStatement = identifierAtStatementStart &&
                        formatContext == FormatContext::InFormat &&
                        (word == "value" || word == "invalue" || word == "picture");
                    if (formatContext == FormatContext::AfterProc) {
                        formatContext = word == "format" ? FormatContext::InFormat : FormatContext::Other;
                    } else if (identifierAtStatementStart) {
                        if (word == "proc") formatContext = FormatContext::AfterProc;
                        else if (word == "data" || word == "run" || word == "quit")
                            formatContext = FormatContext::Other;
                    }
                    if (macroCondition && sc.ch != '.' &&
                        styler.SafeGetCharAt(static_cast<Sci_Position>(styler.GetStartSegment()) - 1) != '.' &&
                        (word == "and" || word == "or" || word == "not")) {
                      sc.ChangeState(SCE_SAS_OPERATOR);
                    }
                    else if (formatStatement || statements.InList(s)) {
                      sc.ChangeState(SCE_SAS_STATEMENT);
                    }
                    else if (blockKeywords.InList(s) && CodeFollows(styler, sc.currentPos, '(')) {
                      sc.ChangeState(SCE_SAS_BLOCK_KEYWORD);
                    }
                    sc.SetState(SCE_SAS_DEFAULT);
                }
                break;
            case SCE_SAS_COMMENTBLOCK:
                if (sc.Match('*', '/')) {
                    sc.Forward();
                    sc.ForwardSetState(SCE_SAS_DEFAULT);
                }
                break;
            case SCE_SAS_COMMENT:
            case SCE_SAS_COMMENTLINE:
                if (sc.Match(';')) {
                    sc.Forward();
                    sc.SetState(SCE_SAS_DEFAULT);
                }
                break;
            case SCE_SAS_STRING:
                if (sc.ch == quote) {
                    if (sc.chNext == quote) {
                        sc.Forward(); // A doubled delimiter represents one literal quote.
                    } else {
                        quote = 0;
                        sc.ForwardSetState(SCE_SAS_DEFAULT);
                    }
                }
                break;
        }

        // Determine if a new state should be entered.
        const bool canReference = sc.state == SCE_SAS_DEFAULT ||
            (sc.state == SCE_SAS_STRING && quote == '"');
        if (canReference && sc.ch == '&' && sc.chPrev != '&')
            referenceEnd = MacroReferenceEnd(sc, styler);
        if (canReference && sc.currentPos < referenceEnd) {
            pendingCall = MacroCall::None;
            if (!macroArguments.empty() && (macroArguments.back() == MacroArgument::First ||
                macroArguments.back() == MacroArgument::CaptionName))
                macroArguments.back() = MacroArgument::Other;
            sc.SetState(SCE_SAS_MACRO_REFERENCE);
            lineHasNonCommentChar = true;
            statementStart = false;
            if (formatContext == FormatContext::AfterProc) formatContext = FormatContext::Other;
        } else if (sc.state == SCE_SAS_DEFAULT) {
            if (inMacroHeader) {
                if (sc.ch == '(') {
                    if (++macroHeaderDepth == 1) macroIdentifierExpected = true;
                } else if (sc.ch == ')' && macroHeaderDepth) {
                    --macroHeaderDepth;
                    macroIdentifierExpected = false;
                } else if (sc.ch == ',' && macroHeaderDepth == 1) {
                    macroIdentifierExpected = true;
                } else if (sc.ch == ';' && macroHeaderDepth <= 1) {
                    inMacroHeader = macroIdentifierExpected = false;
                    macroHeaderDepth = 0;
                }
            }
            // Only parentheses belonging to a macro invocation enter expression
            // mode. Parentheses in a title/version remain ordinary value text.
            const bool inCall = letContext == LetContext::Value && (letCallDepth ||
                (letCallPending && sc.ch == '('));
            if (letCallPending && !IsASpace(sc.ch) && !sc.Match('/', '*'))
                letCallPending = false;
            if (inCall && sc.ch == '(' && letCallDepth < 0x3fff) ++letCallDepth;
            if (inCall && sc.ch == ')') --letCallDepth;
            const bool plainLet = letContext == LetContext::Value && !inCall;
            const bool startsComment = sc.Match('/', '*') || sc.Match('%', '*') ||
                (!plainLet && (sc.Match('/', '/') || (sc.ch == '*' && !lineHasNonCommentChar)));
            if (!IsASpace(sc.ch) && !startsComment) {
                if (sc.ch == '(' && pendingCall == MacroCall::User) {
                    macroArguments.push_back(MacroArgument::First);
                } else if (!macroArguments.empty()) {
                    MacroArgument &argument = macroArguments.back();
                    const bool group = argument == MacroArgument::Group || argument == MacroArgument::CaptionGroup;
                    if (sc.ch == '(') {
                        const bool captionGroup = pendingCall == MacroCall::None && IsCaptionText(argument);
                        macroArguments.push_back(captionGroup ? MacroArgument::CaptionGroup : MacroArgument::Group);
                    } else if (sc.ch == ')') {
                        macroArguments.pop_back();
                    } else if (sc.ch == ',' && !group) {
                        argument = MacroArgument::First;
                    } else if (sc.ch == ';' && !group) {
                        macroArguments.clear();
                    } else if (argument == MacroArgument::CaptionName) {
                        argument = sc.ch == '=' ? MacroArgument::CaptionValue : MacroArgument::Other;
                    } else if (argument == MacroArgument::First && !setWordStart.Contains(sc.ch)) {
                        argument = MacroArgument::Other;
                    }
                }
                pendingCall = MacroCall::None;
            }
            if (sc.ch == ';' && !inCall) macroCondition = false;
            if (letContext == LetContext::Name && sc.ch == '=') {
                letContext = LetContext::Value;
            } else if (letContext != LetContext::Other && !inCall && sc.ch == ';') {
                letContext = LetContext::Other;
                letCallPending = false;
            }

            if (!plainLet && (IsADigit(sc.ch) || (sc.ch == '.' && IsADigit(sc.chNext)))) {
                lineHasNonCommentChar = true;
                sc.SetState(SCE_SAS_NUMBER);
            }
            else if (!plainLet && setWordStart.Contains(sc.ch)) {
                identifierAtStatementStart = statementStart;
                if (statementStart && !inMacroHeader) dataDelimiter = InlineDataDelimiter(sc, styler);
                lineHasNonCommentChar = true;
                sc.SetState(SCE_SAS_IDENTIFIER);
            }
            else if (sc.Match('%', '*') || (sc.Match('*') && !plainLet && !lineHasNonCommentChar)) {
                sc.SetState(SCE_SAS_COMMENT);
            }
            else if (sc.Match('/', '*')) {
                sc.SetState(SCE_SAS_COMMENTBLOCK);
                sc.Forward();	// Eat the * so it isn't used for the end of the comment
            }
            else if (!plainLet && sc.Match('/', '/')) {
                sc.SetState(SCE_SAS_COMMENTLINE);
            }
            else if (sc.ch == '"' || sc.ch == '\'') {
                lineHasNonCommentChar = true;
                quote = sc.ch;
                sc.SetState(SCE_SAS_STRING);
            }
            else if (sc.ch == '%' && (sc.chNext == '\'' || sc.chNext == '"' ||
                ((inCall || inMacroHeader || !macroArguments.empty()) &&
                    (sc.chNext == '(' || sc.chNext == ')' || sc.chNext == ';')))) {
                // Macro-quoted unmatched delimiter, as in %str(%').
                lineHasNonCommentChar = true;
                sc.SetState(SCE_SAS_OPERATOR);
                sc.Forward();
            }
            else if (sc.ch == '%' && (plainLet ? MacroNameStart(sc.chNext) : setWordStart.Contains(sc.chNext))) {
              lineHasNonCommentChar = true;
              sc.SetState(SCE_SAS_MACRO);
            }
            else if (plainLet && sc.ch != ';' && !IsASpace(sc.ch)) {
                lineHasNonCommentChar = true;
                sc.SetState(SCE_SAS_IDENTIFIER);
            }
            else if (isoperator(static_cast<char>(sc.ch))) {
                lineHasNonCommentChar = sc.ch != ';';
                sc.SetState(SCE_SAS_OPERATOR);
            }
            if (sc.state != SCE_SAS_DEFAULT && sc.state != SCE_SAS_COMMENT &&
                sc.state != SCE_SAS_COMMENTLINE && sc.state != SCE_SAS_COMMENTBLOCK) {
                if (formatContext == FormatContext::AfterProc && sc.state != SCE_SAS_IDENTIFIER)
                    formatContext = FormatContext::Other;
                statementStart = sc.state == SCE_SAS_OPERATOR && sc.ch == ';' &&
                    letContext == LetContext::Other && !inMacroHeader;
            }
        }
        if (sc.atLineEnd) {
            styler.SetLineState(sc.currentLine, quote | (nrstrDepth ? NrstrContinues : 0) |
                (macroCondition ? 0x80 : 0) | (dataDelimiter << 8) |
                (statementStart ? 0 : 0x800) | (static_cast<int>(formatContext) << 12) |
                (static_cast<int>(letContext) << 14) | (letCallPending ? 0x10000 : 0) |
                (letCallDepth << 17) |
                (inMacroHeader || pendingCall != MacroCall::None || !macroArguments.empty() ? MacroContextContinues : 0));
        }
    }

    sc.Complete();
}

// Store both the current line's fold level and the next lines in the
// level store to make it easy to pick up with each increment
// and to make it possible to fiddle the current level for "} else {".
static void FoldSASDoc(Sci_PositionU startPos, Sci_Position length, int, WordList *[],
    Accessor &styler) {
    bool foldCompact = styler.GetPropertyInt("fold.compact", 1) != 0;
    bool foldAtElse = styler.GetPropertyInt("fold.at.else", 0) != 0;
    const Sci_PositionU endPos = SASEndWithSectionBorders(styler, startPos + length);
    int visibleChars = 0;
    Sci_Position lineCurrent = styler.GetLine(startPos);
    int levelCurrent = SC_FOLDLEVELBASE;
    if (lineCurrent > 0)
        levelCurrent = styler.LevelAt(lineCurrent - 1) >> 16;
    int levelMinCurrent = levelCurrent;
    int levelNext = levelCurrent;
    char chNext = styler[startPos];
    int styleNext = styler.StyleAt(startPos);
    for (Sci_PositionU i = startPos; i < endPos; i++) {
        char ch = chNext;
        chNext = styler.SafeGetCharAt(i + 1);
        int style = styleNext;
        styleNext = styler.StyleAt(i + 1);
        bool atEOL = (ch == '\r' && chNext != '\n') || (ch == '\n');
        if (style == SCE_R_OPERATOR) {
            if (ch == '{') {
                // Measure the minimum before a '{' to allow
                // folding on "} else {"
                if (levelMinCurrent > levelNext) {
                    levelMinCurrent = levelNext;
                }
                levelNext++;
            }
            else if (ch == '}') {
                levelNext--;
            }
        }
        if (atEOL) {
            int levelUse = levelCurrent;
            if (foldAtElse) {
                levelUse = levelMinCurrent;
            }
            int lev = levelUse | levelNext << 16;
            if (visibleChars == 0 && foldCompact)
                lev |= SC_FOLDLEVELWHITEFLAG;
            if (levelUse < levelNext)
                lev |= SC_FOLDLEVELHEADERFLAG;
            if (lev != styler.LevelAt(lineCurrent)) {
                styler.SetLevel(lineCurrent, lev);
            }
            lineCurrent++;
            levelCurrent = levelNext;
            levelMinCurrent = levelCurrent;
            visibleChars = 0;
        }
        if (!isspacechar(ch))
            visibleChars++;
    }
}


static const char * const SASWordLists[] = {
    "Language Keywords",
	  "Macro Keywords",
    "Types",
    0,
};

extern const LexerModule lmSAS(SCLEX_SAS, ColouriseSASDoc, "sas", FoldSASDoc, SASWordLists);
