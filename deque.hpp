#ifndef SJTU_DEQUE_HPP
#define SJTU_DEQUE_HPP

#include "exceptions.hpp"
#include <cstddef>
#include <utility>

namespace sjtu {

template <class T> class deque {
private:
    static const int BLOCK_CAP = 512;

    struct Block {
        char* storage;
        int head;
        int size;
        Block* prev;
        Block* next;

        Block() : head(0), size(0), prev(nullptr), next(nullptr) {
            storage = new char[BLOCK_CAP * sizeof(T)];
        }

        ~Block() {
            for (int i = 0; i < size; ++i) {
                data(get_idx(i))->~T();
            }
            delete[] storage;
        }

        T* data(int idx) {
            return reinterpret_cast<T*>(storage) + idx;
        }
        const T* data(int idx) const {
            return reinterpret_cast<const T*>(storage) + idx;
        }

        int get_idx(int i) const {
            int idx = head + i;
            if (idx >= BLOCK_CAP) idx -= BLOCK_CAP;
            return idx;
        }

        template <typename U>
        void insert_impl(int pos, U&& value) {
            if (pos < size / 2) {
                head--;
                if (head < 0) head += BLOCK_CAP;
                if (pos == 0) {
                    new (data(get_idx(0))) T(std::forward<U>(value));
                } else {
                    new (data(get_idx(0))) T(std::move(*data(get_idx(1))));
                    for (int i = 1; i < pos; ++i) {
                        *data(get_idx(i)) = std::move(*data(get_idx(i + 1)));
                    }
                    *data(get_idx(pos)) = std::forward<U>(value);
                }
            } else {
                if (pos == size) {
                    new (data(get_idx(size))) T(std::forward<U>(value));
                } else {
                    new (data(get_idx(size))) T(std::move(*data(get_idx(size - 1))));
                    for (int i = size - 1; i > pos; --i) {
                        *data(get_idx(i)) = std::move(*data(get_idx(i - 1)));
                    }
                    *data(get_idx(pos)) = std::forward<U>(value);
                }
            }
            size++;
        }

        void insert(int pos, const T& value) { insert_impl(pos, value); }
        void insert(int pos, T&& value) { insert_impl(pos, std::move(value)); }

        void erase(int pos) {
            if (pos < size / 2) {
                for (int i = pos; i > 0; --i) {
                    *data(get_idx(i)) = std::move(*data(get_idx(i - 1)));
                }
                data(get_idx(0))->~T();
                head++;
                if (head >= BLOCK_CAP) head -= BLOCK_CAP;
            } else {
                for (int i = pos; i < size - 1; ++i) {
                    *data(get_idx(i)) = std::move(*data(get_idx(i + 1)));
                }
                data(get_idx(size - 1))->~T();
            }
            size--;
        }

        void split(Block*& new_block) {
            new_block = new Block();
            int half = size / 2;
            int move_size = size - half;
            for (int i = 0; i < move_size; ++i) {
                new_block->insert(i, std::move(*data(get_idx(half + i))));
            }
            for (int i = 0; i < move_size; ++i) {
                data(get_idx(half + i))->~T();
            }
            size = half;
            
            new_block->next = next;
            new_block->prev = this;
            if (next) next->prev = new_block;
            next = new_block;
        }

        void merge(Block* next_block) {
            for (int i = 0; i < next_block->size; ++i) {
                insert(size, std::move(*next_block->data(next_block->get_idx(i))));
            }
            next = next_block->next;
            if (next) next->prev = this;
            delete next_block;
        }
    };

    Block* head_block;
    Block* tail_block;
    size_t total_size;

    void maintain_insert(Block* b) {
        if (b->size >= BLOCK_CAP) {
            Block* new_block;
            b->split(new_block);
            if (b == tail_block) {
                tail_block = new_block;
            }
        }
    }

    void maintain_erase(Block* b) {
        if (b->size == 0 && head_block != tail_block) {
            if (b->prev) b->prev->next = b->next;
            else head_block = b->next;
            if (b->next) b->next->prev = b->prev;
            else tail_block = b->prev;
            delete b;
            return;
        }
        if (b->next && b->size + b->next->size <= BLOCK_CAP * 3 / 4) {
            Block* next_block = b->next;
            b->merge(next_block);
            if (next_block == tail_block) {
                tail_block = b;
            }
        } else if (b->prev && b->prev->size + b->size <= BLOCK_CAP * 3 / 4) {
            Block* prev_block = b->prev;
            prev_block->merge(b);
            if (b == tail_block) {
                tail_block = prev_block;
            }
        }
    }

public:
    class const_iterator;
    class iterator {
        friend class deque;
        friend class const_iterator;
    private:
        const deque* q;
        Block* b;
        int offset;
    public:
        iterator(const deque* q = nullptr, Block* b = nullptr, int offset = 0)
            : q(q), b(b), offset(offset) {}

        iterator operator+(const int &n) const {
            if (n < 0) return operator-(-n);
            int current_pos = 0;
            bool found = false;
            if (b == nullptr) {
                if (n == 0) return *this;
                throw invalid_iterator();
            }
            Block* curr = q->head_block;
            while (curr) {
                if (curr == b) {
                    current_pos += offset;
                    found = true;
                    break;
                }
                current_pos += curr->size;
                curr = curr->next;
            }
            if (!found) throw invalid_iterator();
            return q->get_iterator(current_pos + n);
        }

        iterator operator-(const int &n) const {
            if (n < 0) return operator+(-n);
            int current_pos = 0;
            bool found = false;
            if (b == nullptr) {
                current_pos = q->total_size;
                found = true;
            } else {
                Block* curr = q->head_block;
                while (curr) {
                    if (curr == b) {
                        current_pos += offset;
                        found = true;
                        break;
                    }
                    current_pos += curr->size;
                    curr = curr->next;
                }
            }
            if (!found) throw invalid_iterator();
            return q->get_iterator(current_pos - n);
        }

        int operator-(const iterator &rhs) const {
            if (q != rhs.q) throw invalid_iterator();
            int pos1 = 0, pos2 = 0;
            bool found1 = false, found2 = false;
            if (b == nullptr) { found1 = true; pos1 = q->total_size; }
            if (rhs.b == nullptr) { found2 = true; pos2 = q->total_size; }
            
            Block* curr = q->head_block;
            int current_pos = 0;
            while (curr) {
                if (!found1 && curr == b) {
                    pos1 = current_pos + offset;
                    found1 = true;
                }
                if (!found2 && curr == rhs.b) {
                    pos2 = current_pos + rhs.offset;
                    found2 = true;
                }
                if (found1 && found2) break;
                current_pos += curr->size;
                curr = curr->next;
            }
            if (!found1 || !found2) throw invalid_iterator();
            return pos1 - pos2;
        }

        iterator &operator+=(const int &n) {
            *this = *this + n;
            return *this;
        }

        iterator &operator-=(const int &n) {
            *this = *this - n;
            return *this;
        }

        iterator operator++(int) {
            iterator tmp = *this;
            *this = *this + 1;
            return tmp;
        }

        iterator &operator++() {
            *this = *this + 1;
            return *this;
        }

        iterator operator--(int) {
            iterator tmp = *this;
            *this = *this - 1;
            return tmp;
        }

        iterator &operator--() {
            *this = *this - 1;
            return *this;
        }

        T &operator*() const {
            if (b == nullptr) throw invalid_iterator();
            Block* curr = q->head_block;
            bool found = false;
            while (curr) {
                if (curr == b) {
                    if (offset < 0 || offset >= curr->size) throw invalid_iterator();
                    found = true;
                    break;
                }
                curr = curr->next;
            }
            if (!found) throw invalid_iterator();
            return *b->data(b->get_idx(offset));
        }

        T *operator->() const noexcept {
            return b->data(b->get_idx(offset));
        }

        bool operator==(const iterator &rhs) const {
            return q == rhs.q && b == rhs.b && offset == rhs.offset;
        }

        bool operator==(const const_iterator &rhs) const {
            return q == rhs.q && b == rhs.b && offset == rhs.offset;
        }

        bool operator!=(const iterator &rhs) const {
            return !(*this == rhs);
        }

        bool operator!=(const const_iterator &rhs) const {
            return !(*this == rhs);
        }
    };

    class const_iterator {
        friend class deque;
        friend class iterator;
    private:
        const deque* q;
        Block* b;
        int offset;
    public:
        const_iterator(const deque* q = nullptr, Block* b = nullptr, int offset = 0)
            : q(q), b(b), offset(offset) {}
        const_iterator(const iterator& other)
            : q(other.q), b(other.b), offset(other.offset) {}

        const_iterator operator+(const int &n) const {
            if (n < 0) return operator-(-n);
            int current_pos = 0;
            bool found = false;
            if (b == nullptr) {
                if (n == 0) return *this;
                throw invalid_iterator();
            }
            Block* curr = q->head_block;
            while (curr) {
                if (curr == b) {
                    current_pos += offset;
                    found = true;
                    break;
                }
                current_pos += curr->size;
                curr = curr->next;
            }
            if (!found) throw invalid_iterator();
            return q->cget_iterator(current_pos + n);
        }

        const_iterator operator-(const int &n) const {
            if (n < 0) return operator+(-n);
            int current_pos = 0;
            bool found = false;
            if (b == nullptr) {
                current_pos = q->total_size;
                found = true;
            } else {
                Block* curr = q->head_block;
                while (curr) {
                    if (curr == b) {
                        current_pos += offset;
                        found = true;
                        break;
                    }
                    current_pos += curr->size;
                    curr = curr->next;
                }
            }
            if (!found) throw invalid_iterator();
            return q->cget_iterator(current_pos - n);
        }

        int operator-(const const_iterator &rhs) const {
            if (q != rhs.q) throw invalid_iterator();
            int pos1 = 0, pos2 = 0;
            bool found1 = false, found2 = false;
            if (b == nullptr) { found1 = true; pos1 = q->total_size; }
            if (rhs.b == nullptr) { found2 = true; pos2 = q->total_size; }
            
            Block* curr = q->head_block;
            int current_pos = 0;
            while (curr) {
                if (!found1 && curr == b) {
                    pos1 = current_pos + offset;
                    found1 = true;
                }
                if (!found2 && curr == rhs.b) {
                    pos2 = current_pos + rhs.offset;
                    found2 = true;
                }
                if (found1 && found2) break;
                current_pos += curr->size;
                curr = curr->next;
            }
            if (!found1 || !found2) throw invalid_iterator();
            return pos1 - pos2;
        }

        const_iterator &operator+=(const int &n) {
            *this = *this + n;
            return *this;
        }

        const_iterator &operator-=(const int &n) {
            *this = *this - n;
            return *this;
        }

        const_iterator operator++(int) {
            const_iterator tmp = *this;
            *this = *this + 1;
            return tmp;
        }

        const_iterator &operator++() {
            *this = *this + 1;
            return *this;
        }

        const_iterator operator--(int) {
            const_iterator tmp = *this;
            *this = *this - 1;
            return tmp;
        }

        const_iterator &operator--() {
            *this = *this - 1;
            return *this;
        }

        const T &operator*() const {
            if (b == nullptr) throw invalid_iterator();
            Block* curr = q->head_block;
            bool found = false;
            while (curr) {
                if (curr == b) {
                    if (offset < 0 || offset >= curr->size) throw invalid_iterator();
                    found = true;
                    break;
                }
                curr = curr->next;
            }
            if (!found) throw invalid_iterator();
            return *b->data(b->get_idx(offset));
        }

        const T *operator->() const noexcept {
            return b->data(b->get_idx(offset));
        }

        bool operator==(const iterator &rhs) const {
            return q == rhs.q && b == rhs.b && offset == rhs.offset;
        }

        bool operator==(const const_iterator &rhs) const {
            return q == rhs.q && b == rhs.b && offset == rhs.offset;
        }

        bool operator!=(const iterator &rhs) const {
            return !(*this == rhs);
        }

        bool operator!=(const const_iterator &rhs) const {
            return !(*this == rhs);
        }
    };

    iterator get_iterator(int global_pos) const {
        if (global_pos < 0 || global_pos > total_size) throw index_out_of_bound();
        if (global_pos == total_size) return iterator(this, nullptr, 0);
        Block* curr = head_block;
        while (curr) {
            if (global_pos < curr->size) {
                return iterator(this, curr, global_pos);
            }
            global_pos -= curr->size;
            curr = curr->next;
        }
        return iterator(this, nullptr, 0);
    }

    const_iterator cget_iterator(int global_pos) const {
        if (global_pos < 0 || global_pos > total_size) throw index_out_of_bound();
        if (global_pos == total_size) return const_iterator(this, nullptr, 0);
        Block* curr = head_block;
        while (curr) {
            if (global_pos < curr->size) {
                return const_iterator(this, curr, global_pos);
            }
            global_pos -= curr->size;
            curr = curr->next;
        }
        return const_iterator(this, nullptr, 0);
    }

    deque() {
        head_block = tail_block = new Block();
        total_size = 0;
    }

    deque(const deque &other) {
        head_block = tail_block = nullptr;
        total_size = other.total_size;
        Block* curr = other.head_block;
        Block* prev_new = nullptr;
        while (curr) {
            Block* new_block = new Block();
            new_block->size = curr->size;
            new_block->head = curr->head;
            for (int i = 0; i < curr->size; ++i) {
                new (new_block->data(new_block->get_idx(i))) T(*curr->data(curr->get_idx(i)));
            }
            if (!head_block) head_block = new_block;
            if (prev_new) {
                prev_new->next = new_block;
                new_block->prev = prev_new;
            }
            prev_new = new_block;
            tail_block = new_block;
            curr = curr->next;
        }
        if (!head_block) {
            head_block = tail_block = new Block();
        }
    }

    ~deque() {
        Block* curr = head_block;
        while (curr) {
            Block* next = curr->next;
            delete curr;
            curr = next;
        }
    }

    deque &operator=(const deque &other) {
        if (this == &other) return *this;
        clear();
        delete head_block;
        head_block = tail_block = nullptr;
        total_size = other.total_size;
        Block* curr = other.head_block;
        Block* prev_new = nullptr;
        while (curr) {
            Block* new_block = new Block();
            new_block->size = curr->size;
            new_block->head = curr->head;
            for (int i = 0; i < curr->size; ++i) {
                new (new_block->data(new_block->get_idx(i))) T(*curr->data(curr->get_idx(i)));
            }
            if (!head_block) head_block = new_block;
            if (prev_new) {
                prev_new->next = new_block;
                new_block->prev = prev_new;
            }
            prev_new = new_block;
            tail_block = new_block;
            curr = curr->next;
        }
        if (!head_block) {
            head_block = tail_block = new Block();
        }
        return *this;
    }

    T &at(const size_t &pos) {
        if (pos >= total_size) throw index_out_of_bound();
        Block* curr = head_block;
        size_t p = pos;
        while (curr) {
            if (p < curr->size) {
                return *curr->data(curr->get_idx(p));
            }
            p -= curr->size;
            curr = curr->next;
        }
        throw index_out_of_bound();
    }

    const T &at(const size_t &pos) const {
        if (pos >= total_size) throw index_out_of_bound();
        Block* curr = head_block;
        size_t p = pos;
        while (curr) {
            if (p < curr->size) {
                return *curr->data(curr->get_idx(p));
            }
            p -= curr->size;
            curr = curr->next;
        }
        throw index_out_of_bound();
    }

    T &operator[](const size_t &pos) { return at(pos); }
    const T &operator[](const size_t &pos) const { return at(pos); }

    const T &front() const {
        if (total_size == 0) throw container_is_empty();
        return *head_block->data(head_block->get_idx(0));
    }

    const T &back() const {
        if (total_size == 0) throw container_is_empty();
        return *tail_block->data(tail_block->get_idx(tail_block->size - 1));
    }

    iterator begin() {
        if (total_size == 0) return end();
        return iterator(this, head_block, 0);
    }
    const_iterator cbegin() const {
        if (total_size == 0) return cend();
        return const_iterator(this, head_block, 0);
    }

    iterator end() {
        return iterator(this, nullptr, 0);
    }
    const_iterator cend() const {
        return const_iterator(this, nullptr, 0);
    }

    bool empty() const { return total_size == 0; }
    size_t size() const { return total_size; }

    void clear() {
        Block* curr = head_block;
        while (curr) {
            Block* next = curr->next;
            delete curr;
            curr = next;
        }
        head_block = tail_block = new Block();
        total_size = 0;
    }

    iterator insert(iterator pos, const T &value) {
        if (pos.q != this) throw invalid_iterator();
        Block* curr = head_block;
        int global_pos = 0;
        bool found = false;
        if (pos.b == nullptr && pos.offset == 0) {
            found = true;
            global_pos = total_size;
        } else {
            while (curr) {
                if (curr == pos.b) {
                    if (pos.offset < 0 || pos.offset > curr->size) throw invalid_iterator();
                    found = true;
                    global_pos += pos.offset;
                    break;
                }
                global_pos += curr->size;
                curr = curr->next;
            }
        }
        if (!found) throw invalid_iterator();
        
        if (pos.b == nullptr) {
            tail_block->insert(tail_block->size, value);
            total_size++;
            maintain_insert(tail_block);
            return get_iterator(global_pos);
        } else {
            pos.b->insert(pos.offset, value);
            total_size++;
            maintain_insert(pos.b);
            return get_iterator(global_pos);
        }
    }

    iterator erase(iterator pos) {
        if (pos.q != this) throw invalid_iterator();
        if (pos.b == nullptr) throw invalid_iterator();
        Block* curr = head_block;
        int global_pos = 0;
        bool found = false;
        while (curr) {
            if (curr == pos.b) {
                if (pos.offset < 0 || pos.offset >= curr->size) throw invalid_iterator();
                found = true;
                global_pos += pos.offset;
                break;
            }
            global_pos += curr->size;
            curr = curr->next;
        }
        if (!found) throw invalid_iterator();

        pos.b->erase(pos.offset);
        total_size--;
        maintain_erase(pos.b);
        return get_iterator(global_pos);
    }

    void push_back(const T &value) {
        tail_block->insert(tail_block->size, value);
        total_size++;
        maintain_insert(tail_block);
    }

    void pop_back() {
        if (total_size == 0) throw container_is_empty();
        tail_block->erase(tail_block->size - 1);
        total_size--;
        maintain_erase(tail_block);
    }

    void push_front(const T &value) {
        head_block->insert(0, value);
        total_size++;
        maintain_insert(head_block);
    }

    void pop_front() {
        if (total_size == 0) throw container_is_empty();
        head_block->erase(0);
        total_size--;
        maintain_erase(head_block);
    }
};

}

#endif