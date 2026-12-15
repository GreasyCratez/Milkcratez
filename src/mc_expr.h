// mc_expr.h - a small compiler for the equations inside .milk presets ("zoom = zoom + 0.02*sin(time);").
//
// Written from the documented language (preset authoring guide), no code taken from any player. Each statement becomes
// stack bytecode; a statement that does not parse is skipped, the rest of the preset still runs. Nothing here can write
// outside its own variables, loop for ever or divide by zero, so a broken preset from the internet cannot hurt the MPC.
// SPDX-License-Identifier: MIT
#ifndef MC_EXPR_H
#define MC_EXPR_H

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

namespace mc {

class Vars                                                  // named numbers shared by some pieces of code
{
public:
    int slot(const std::string& name)
    {
        auto it = index_.find(name);
        if (it != index_.end()) return it->second;
        if (v.size() >= 4096) return 0;
        const int i = (int)v.size();
        index_[name] = i; v.push_back(0.0);
        return i;
    }
    double& operator[](int i) { return v[(size_t)i]; }
    std::vector<double> v;
private:
    std::unordered_map<std::string, int> index_;
};

class Code
{
public:
    int skipped = 0;                                        // statements that did not parse
    bool empty() const { return ops_.empty(); }

    void compile(const std::string& text, Vars& vars)
    {
        ops_.clear(); skipped = 0; vars_ = &vars;
        std::string s; s.reserve(text.size());
        for (size_t i = 0; i < text.size(); ++i)            // comments out, lower case, no white space
        {
            if (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '/') { while (i < text.size() && text[i] != '\n') ++i; continue; }
            if (text[i] == '/' && i + 1 < text.size() && text[i + 1] == '*')
            { const size_t e = text.find("*/", i + 2); if (e == std::string::npos) break; i = e + 1; continue; }
            if (!std::isspace((unsigned char)text[i])) s += (char)std::tolower((unsigned char)text[i]);
        }
        size_t a = 0;
        while (a < s.size())
        {
            size_t b = s.find(';', a);
            if (b == std::string::npos) b = s.size();
            if (b > a) statement(s.substr(a, b - a));
            a = b + 1;
        }
    }

    void run(Vars& vars) const
    {
        double st[kStack]; int sp = 0;
        double* v = vars.v.data();
        for (const Op& o : ops_)
        {
            switch (o.c)
            {
                case NUM: st[sp++] = o.k; break;
                case GET: st[sp++] = v[o.i]; break;
                case SET: { const double x = st[sp - 1]; st[sp - 1] = v[o.i] = std::isfinite(x) ? x : 0.0; break; }
                case POP: sp = 0; break;
                case ADD: --sp; st[sp - 1] += st[sp]; break;
                case SUB: --sp; st[sp - 1] -= st[sp]; break;
                case MUL: --sp; st[sp - 1] *= st[sp]; break;
                case DIV: --sp; st[sp - 1] = std::fabs(st[sp]) < 1e-12 ? 0.0 : st[sp - 1] / st[sp]; break;
                case MOD: { --sp; const int64_t d = toInt(st[sp]); st[sp - 1] = d == 0 ? 0.0 : (double)(toInt(st[sp - 1]) % d); break; }
                case OR:  --sp; st[sp - 1] = (double)(toInt(st[sp - 1]) | toInt(st[sp])); break;
                case AND: --sp; st[sp - 1] = (double)(toInt(st[sp - 1]) & toInt(st[sp])); break;
                case NEG: st[sp - 1] = -st[sp - 1]; break;
                case FINT: st[sp - 1] = (double)toInt(st[sp - 1]); break;
                case FABS: st[sp - 1] = std::fabs(st[sp - 1]); break;
                case FSIN: st[sp - 1] = std::sin(st[sp - 1]); break;
                case FCOS: st[sp - 1] = std::cos(st[sp - 1]); break;
                case FTAN: st[sp - 1] = std::tan(st[sp - 1]); break;
                case FASIN: st[sp - 1] = std::asin(st[sp - 1]); break;
                case FACOS: st[sp - 1] = std::acos(st[sp - 1]); break;
                case FATAN: st[sp - 1] = std::atan(st[sp - 1]); break;
                case FATAN2: --sp; st[sp - 1] = std::atan2(st[sp - 1], st[sp]); break;
                case FSQR: st[sp - 1] *= st[sp - 1]; break;
                case FSQRT: st[sp - 1] = std::sqrt(std::fabs(st[sp - 1])); break;
                case FPOW: { --sp; const double p = std::pow(st[sp - 1], st[sp]); st[sp - 1] = std::isfinite(p) ? p : 0.0; break; }
                case FEXP: st[sp - 1] = std::exp(st[sp - 1]); break;
                case FLOG: st[sp - 1] = std::log(std::fabs(st[sp - 1]) + 1e-30); break;
                case FLOG10: st[sp - 1] = std::log10(std::fabs(st[sp - 1]) + 1e-30); break;
                case FSIGN: st[sp - 1] = st[sp - 1] > 0 ? 1.0 : (st[sp - 1] < 0 ? -1.0 : 0.0); break;
                case FMIN: --sp; st[sp - 1] = std::fmin(st[sp - 1], st[sp]); break;
                case FMAX: --sp; st[sp - 1] = std::fmax(st[sp - 1], st[sp]); break;
                case FSIGMOID: { --sp; const double e = 1.0 + std::exp(-st[sp - 1] * st[sp]); st[sp - 1] = 1.0 / e; break; }
                case FRAND: { const int64_t n = toInt(st[sp - 1]); st[sp - 1] = n < 1 ? 0.0 : (double)(rnd() % (uint32_t)(n > 1000000 ? 1000000 : n)); break; }
                case FBNOT: st[sp - 1] = std::fabs(st[sp - 1]) < 1e-5 ? 1.0 : 0.0; break;
                case FBOR: --sp; st[sp - 1] = (std::fabs(st[sp - 1]) > 1e-5 || std::fabs(st[sp]) > 1e-5) ? 1.0 : 0.0; break;
                case FBAND: --sp; st[sp - 1] = (std::fabs(st[sp - 1]) > 1e-5 && std::fabs(st[sp]) > 1e-5) ? 1.0 : 0.0; break;
                case FEQ: --sp; st[sp - 1] = std::fabs(st[sp - 1] - st[sp]) < 1e-5 ? 1.0 : 0.0; break;
                case FABOVE: --sp; st[sp - 1] = st[sp - 1] > st[sp] ? 1.0 : 0.0; break;
                case FBELOW: --sp; st[sp - 1] = st[sp - 1] < st[sp] ? 1.0 : 0.0; break;
                case FIF: sp -= 2; st[sp - 1] = std::fabs(st[sp - 1]) > 1e-5 ? st[sp] : st[sp + 1]; break;
            }
        }
    }

    static uint32_t rnd() { static thread_local uint32_t s = 0x9E3779B9u; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }

private:
    static constexpr int kStack = 64;
    enum C : uint8_t { NUM, GET, SET, POP, ADD, SUB, MUL, DIV, MOD, OR, AND, NEG, FINT, FABS, FSIN, FCOS, FTAN, FASIN, FACOS, FATAN,
                       FATAN2, FSQR, FSQRT, FPOW, FEXP, FLOG, FLOG10, FSIGN, FMIN, FMAX, FSIGMOID, FRAND, FBNOT, FBOR, FBAND, FEQ,
                       FABOVE, FBELOW, FIF };
    struct Op { C c; int i; double k; };
    struct Fn { const char* n; C c; int args; };

    static int64_t toInt(double x) { return (x > -9.0e15 && x < 9.0e15) ? (int64_t)x : 0; }

    void emit(C c, int pops, int pushes, int i = 0, double k = 0.0)
    {
        ops_.push_back({ c, i, k });
        depth_ += pushes - pops;
        if (depth_ >= kStack - 2) ok_ = false;
    }

    void statement(const std::string& s)
    {
        const size_t keep = ops_.size();
        s_ = s; p_ = 0; ok_ = true; depth_ = 0; nest_ = 0;
        assignment();
        if (!ok_ || p_ != s_.size()) { ops_.resize(keep); ++skipped; return; }
        emit(POP, 1, 0);
    }

    bool ident(std::string& out)
    {
        size_t q = p_;
        if (q < s_.size() && (std::isalpha((unsigned char)s_[q]) || s_[q] == '_'))
        {
            while (q < s_.size() && (std::isalnum((unsigned char)s_[q]) || s_[q] == '_')) ++q;
            out = s_.substr(p_, q - p_);
            return true;
        }
        return false;
    }
    char at(size_t o = 0) const { return p_ + o < s_.size() ? s_[p_ + o] : '\0'; }
    bool eat(char c) { if (at() == c) { ++p_; return true; } return false; }

    void assignment()
    {
        if (++nest_ > 60) { ok_ = false; return; }          // a bomb of brackets must not use up the stack
        std::string name; const size_t start = p_;
        if (ident(name))
        {
            p_ += name.size();
            if (at() == '=' && at(1) != '=') { ++p_; const int i = vars_->slot(name); assignment(); emit(SET, 1, 1, i); --nest_; return; }
            if ((at() == '+' || at() == '-' || at() == '*' || at() == '/') && at(1) == '=')
            {
                const char c = at(); p_ += 2; const int i = vars_->slot(name);
                emit(GET, 0, 1, i); assignment();
                emit(c == '+' ? ADD : c == '-' ? SUB : c == '*' ? MUL : DIV, 2, 1); emit(SET, 1, 1, i); --nest_; return;
            }
            p_ = start;
        }
        logic();
        --nest_;
    }
    void logic()
    {
        bits();
        while (ok_)
        {
            if (at() == '&' && at(1) == '&') { p_ += 2; bits(); emit(FBAND, 2, 1); }
            else if (at() == '|' && at(1) == '|') { p_ += 2; bits(); emit(FBOR, 2, 1); }
            else break;
        }
    }
    void bits()
    {
        compare();
        while (ok_)
        {
            if (at() == '|' && at(1) != '|') { ++p_; compare(); emit(OR, 2, 1); }
            else if (at() == '&' && at(1) != '&') { ++p_; compare(); emit(AND, 2, 1); }
            else break;
        }
    }
    void compare()
    {
        sum();
        while (ok_)
        {
            if (at() == '=' && at(1) == '=') { p_ += 2; sum(); emit(FEQ, 2, 1); }
            else if (at() == '!' && at(1) == '=') { p_ += 2; sum(); emit(FEQ, 2, 1); emit(FBNOT, 1, 1); }
            else if (at() == '>' && at(1) == '=') { p_ += 2; sum(); emit(FBELOW, 2, 1); emit(FBNOT, 1, 1); }
            else if (at() == '<' && at(1) == '=') { p_ += 2; sum(); emit(FABOVE, 2, 1); emit(FBNOT, 1, 1); }
            else if (at() == '>') { ++p_; sum(); emit(FABOVE, 2, 1); }
            else if (at() == '<') { ++p_; sum(); emit(FBELOW, 2, 1); }
            else break;
        }
    }
    void sum()
    {
        product();
        while (ok_)
        {
            if (eat('+')) { product(); emit(ADD, 2, 1); }
            else if (eat('-')) { product(); emit(SUB, 2, 1); }
            else break;
        }
    }
    void product()
    {
        unary();
        while (ok_)
        {
            if (eat('*')) { unary(); emit(MUL, 2, 1); }
            else if (eat('/')) { unary(); emit(DIV, 2, 1); }
            else if (eat('%')) { unary(); emit(MOD, 2, 1); }
            else break;
        }
    }
    void unary()
    {
        bool neg = false, inv = false;
        while (at() == '-' || at() == '+' || (at() == '!' && at(1) != '=')) { if (at() == '-') neg = !neg; if (at() == '!') inv = true; ++p_; }
        power();
        if (inv) emit(FBNOT, 1, 1);
        if (neg) emit(NEG, 1, 1);
    }
    void power()
    {
        atom();
        if (ok_ && eat('^'))
        {
            if (++nest_ > 60) { ok_ = false; return; }
            unary(); emit(FPOW, 2, 1); --nest_;
        }
    }
    void atom()
    {
        if (!ok_) return;
        if (eat('(')) { assignment(); if (!eat(')')) ok_ = false; return; }
        if (std::isdigit((unsigned char)at()) || at() == '.')
        {
            size_t q = p_; std::string n;                   // by hand: strtod would follow the locale
            while (q < s_.size() && (std::isdigit((unsigned char)s_[q]) || s_[q] == '.')) n += s_[q++];
            double whole = 0, frac = 0, scale = 1; bool dot = false;
            for (char c : n) { if (c == '.') dot = true; else if (dot) { scale *= 0.1; frac += (c - '0') * scale; } else whole = whole * 10 + (c - '0'); }
            p_ = q; emit(NUM, 0, 1, 0, whole + frac); return;
        }
        std::string name;
        if (!ident(name)) { ok_ = false; return; }
        p_ += name.size();
        if (!eat('('))
        {
            if (name == "$pi") emit(NUM, 0, 1, 0, 3.14159265358979);
            else emit(GET, 0, 1, vars_->slot(name));
            return;
        }
        static const Fn fns[] = {
            { "int", FINT, 1 }, { "floor", FINT, 1 }, { "abs", FABS, 1 }, { "sin", FSIN, 1 }, { "cos", FCOS, 1 }, { "tan", FTAN, 1 },
            { "asin", FASIN, 1 }, { "acos", FACOS, 1 }, { "atan", FATAN, 1 }, { "atan2", FATAN2, 2 }, { "sqr", FSQR, 1 },
            { "sqrt", FSQRT, 1 }, { "pow", FPOW, 2 }, { "exp", FEXP, 1 }, { "log", FLOG, 1 }, { "log10", FLOG10, 1 },
            { "sign", FSIGN, 1 }, { "min", FMIN, 2 }, { "max", FMAX, 2 }, { "sigmoid", FSIGMOID, 2 }, { "rand", FRAND, 1 },
            { "bnot", FBNOT, 1 }, { "bor", FBOR, 2 }, { "band", FBAND, 2 }, { "equal", FEQ, 2 }, { "above", FABOVE, 2 },
            { "below", FBELOW, 2 }, { "if", FIF, 3 } };
        for (const Fn& f : fns)
        {
            if (name != f.n) continue;
            for (int a = 0; a < f.args && ok_; ++a) { if (a && !eat(',')) { ok_ = false; return; } assignment(); }
            if (!eat(')')) ok_ = false;
            emit(f.c, f.args, 1);
            return;
        }
        ok_ = false;                                        // megabuf, loop ... : not supported
    }

    std::vector<Op> ops_;
    Vars* vars_ = nullptr;
    std::string s_;
    size_t p_ = 0;
    bool ok_ = true;
    int depth_ = 0, nest_ = 0;
};

} // namespace mc
#endif
