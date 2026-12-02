#pragma once
#include <stdint.h>
#include <stddef.h>

#include <memory.h>
#include <scheduling/spinlock/spinlock.h>
#include <math.h>

namespace kstd {
    template <typename T>
    class buffer {
        private:
            void expand_buffer(size_t size) {
                if (current_size >= size) return;
                
                T *tmp = new T[size];
                if (this->buf_ptr) {
                    memcpy(tmp, this->buf_ptr, this->current_size * sizeof(T));
                    delete[] this->buf_ptr;
                }

                this->buf_ptr = tmp;
                this->current_size = size;
            }
            
        public:
            buffer() {
                this->buf_ptr = nullptr;
                this->current_size = 0;
                this->write_ptr = 0;
            }
            
            ~buffer() {
                if (this->buf_ptr) {
                    delete[] this->buf_ptr;
                }
            }

            void lock() {
                this->spinlock.lock();
            }

            void unlock() {
                this->spinlock.unlock();
            }

            size_t size() {
                return this->current_size;
            }

            size_t data_length() {
                return this->write_ptr;
            }

            size_t read(T *out_buffer, size_t size) {
                size_t to_read = min(size, this->write_ptr);
                if (to_read == 0) return 0;

                memcpy(out_buffer, this->buf_ptr, to_read * sizeof(T));

                size_t remaining = this->write_ptr - to_read;
                if (remaining > 0) {
                    memmove(this->buf_ptr, this->buf_ptr + to_read, remaining * sizeof(T));
                }

                this->write_ptr = remaining;
                return to_read;
            }

            size_t write(const T *in_buffer, size_t size) {
                if (size == 0) return 0;
                
                expand_buffer(this->write_ptr + size);

                memcpy(this->buf_ptr + this->write_ptr, in_buffer, size * sizeof(T));
                this->write_ptr += size;

                return size;
            }
            
        private:
            T *buf_ptr; 
            size_t current_size;
            size_t write_ptr;

            spinlock2_t spinlock;
    };
}