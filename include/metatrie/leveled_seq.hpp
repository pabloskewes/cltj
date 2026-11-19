#ifndef CLTJ_LEVELED_SEQ_HPP
#define CLTJ_LEVELED_SEQ_HPP

#include <sdsl/int_vector.hpp>
#include <sdsl/structure_tree.hpp>
#include <sdsl/util.hpp>

#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace cltj {

/**
 * @brief A sequence of labels stored as consecutive parts, one per trie level, each
 *        bit-compressed with its own width.
 *
 * The labels of a level are contiguous in BFS order, so position i belongs to the part p with
 * end[p-1] <= i < end[p]. Predicates (a few thousand ids) and subjects/objects (hundreds of
 * millions) then stop sharing one width. There are at most 3 parts; access compares i with
 * the part boundaries, which is predictable inside a child range, since a range never crosses
 * levels.
 */
class leveled_seq {
  public:
    typedef uint64_t size_type;
    typedef uint64_t value_type;

  private:
    std::vector<sdsl::int_vector<>> m_part;
    std::vector<size_type> m_end;  // m_end[p] = first position after part p
    size_type m_end0 = 0, m_end1 = 0;  // cached m_end[0], m_end[1] (or the size)
    const sdsl::int_vector<>* m_p0 = nullptr;
    const sdsl::int_vector<>* m_p1 = nullptr;
    const sdsl::int_vector<>* m_p2 = nullptr;

    void bind() {
        const size_type n = size();
        m_end0 = m_end.size() > 0 ? m_end[0] : n;
        m_end1 = m_end.size() > 1 ? m_end[1] : n;
        static const sdsl::int_vector<> empty;
        m_p0 = m_part.size() > 0 ? &m_part[0] : &empty;
        m_p1 = m_part.size() > 1 ? &m_part[1] : &empty;
        m_p2 = m_part.size() > 2 ? &m_part[2] : &empty;
    }

  public:
    leveled_seq() { bind(); }

    /**
     * @param seq   the whole sequence, at any width
     * @param ends  ends of the levels (increasing, the last one equal to seq.size()); empty
     *              parts are allowed
     */
    leveled_seq(const sdsl::int_vector<>& seq, const std::vector<size_type>& ends) {
        if (ends.empty() || ends.back() != seq.size() || ends.size() > 3)
            throw std::runtime_error("leveled_seq: level ends must cover the sequence in at most 3 parts");
        size_type b = 0;
        for (size_type e: ends) {
            if (e < b)
                throw std::runtime_error("leveled_seq: level ends must be increasing");
            sdsl::int_vector<> part(e - b, 0, seq.width());
            for (size_type i = b; i < e; ++i)
                part[i - b] = seq[i];
            sdsl::util::bit_compress(part);
            m_part.push_back(std::move(part));
            m_end.push_back(e);
            b = e;
        }
        bind();
    }

    leveled_seq(const leveled_seq& o) : m_part(o.m_part), m_end(o.m_end) { bind(); }
    leveled_seq(leveled_seq&& o) noexcept : m_part(std::move(o.m_part)), m_end(std::move(o.m_end)) { bind(); }
    leveled_seq& operator=(const leveled_seq& o) {
        if (this != &o) {
            m_part = o.m_part;
            m_end = o.m_end;
            bind();
        }
        return *this;
    }
    leveled_seq& operator=(leveled_seq&& o) noexcept {
        if (this != &o) {
            m_part = std::move(o.m_part);
            m_end = std::move(o.m_end);
            bind();
        }
        return *this;
    }
    void swap(leveled_seq& o) {
        m_part.swap(o.m_part);
        m_end.swap(o.m_end);
        bind();
        o.bind();
    }

    inline value_type operator[](size_type i) const {
        if (i < m_end0)
            return (*m_p0)[i];
        if (i < m_end1)
            return (*m_p1)[i - m_end0];
        return (*m_p2)[i - m_end1];
    }

    size_type size() const { return m_end.empty() ? 0 : m_end.back(); }

    size_type parts() const { return m_part.size(); }

    const sdsl::int_vector<>& part(size_type p) const { return m_part[p]; }

    //! The largest width of the parts (what a single width would have used at least)
    uint8_t width() const {
        uint8_t w = 0;
        for (const auto& p: m_part)
            w = std::max<uint8_t>(w, p.width());
        return w;
    }

    bool operator==(const leveled_seq& o) const {
        if (size() != o.size())
            return false;
        for (size_type i = 0; i < size(); ++i)
            if ((*this)[i] != o[i])
                return false;
        return true;
    }

    size_type serialize(std::ostream& out, sdsl::structure_tree_node* v = nullptr, std::string name = "") const {
        sdsl::structure_tree_node* child = sdsl::structure_tree::add_child(v, name, sdsl::util::class_name(*this));
        size_type written = 0;
        uint64_t np = m_part.size();
        written += sdsl::write_member(np, out, child, "parts");
        for (size_type p = 0; p < np; ++p) {
            written += sdsl::write_member(m_end[p], out, child, "end");
            written += m_part[p].serialize(out, child, "part");
        }
        sdsl::structure_tree::add_size(child, written);
        return written;
    }

    void load(std::istream& in) {
        uint64_t np = 0;
        sdsl::read_member(np, in);
        if (!in || np > 3)
            throw std::runtime_error("leveled_seq::load: bad stream");
        m_part.assign(np, sdsl::int_vector<>());
        m_end.assign(np, 0);
        for (size_type p = 0; p < np; ++p) {
            sdsl::read_member(m_end[p], in);
            m_part[p].load(in);
        }
        bind();
    }
};

}  // namespace cltj

#endif
