// SPDX - License - Identifier : AGPL - 3.0 - or -later
// Copyright(C) 2026 Anthony Charretier
#pragma once
#include <atomic>
#include <vector>

namespace grmg
{

    template <typename T>
    class Mailbox
    {
    public:
        Mailbox() : incoming(nullptr), active(nullptr) {}

        ~Mailbox()
        {
            collect();
            delete incoming.exchange(nullptr);
            delete active;
        }

        void post(T *newModel)
        {
            T *old = incoming.exchange(newModel, std::memory_order_acq_rel);
            if (old)
                trash.push_back(old);
        }

        void collect()
        {
            for (auto *ptr : trash)
            {
                delete ptr;
            }
            trash.clear();
        }

        T *take()
        {
            T *fresh = incoming.exchange(nullptr, std::memory_order_acquire);
            if (fresh)
            {
                if (active)
                    trash.push_back(active);
                active = fresh;
                return active;
            }
            return nullptr;
        }

        T *getActive() const { return active; }

    private:
        std::atomic<T *> incoming;
        T *active;
        std::vector<T *> trash;
    };

} // namespace grmg