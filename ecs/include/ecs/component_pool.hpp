#ifndef COMPONENT_POOL_HPP
#define COMPONENT_POOL_HPP

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <cassert>
#include "ecs/icomponent_pool.hpp"
#include "ecs/entity.hpp"

// Exception-safety / type requirements:
//  - erase() requires a noexcept move assignment and destructor.
//  - emplace() requires a noexcept move constructor, or a copy constructor:
//    std::vector may relocate elements when it grows, and a throwing move of a
//    non-copyable type would leave the pool unable to roll back (no strong
//    guarantee). Copyable types keep the strong guarantee via copy relocation.
//    These constraints may be refined during the optimisation phase.
//
// Invalidation contract:
//  - Any structural modification (emplace, erase, and assignment to or from
//    the pool) invalidates every reference, pointer and span previously
//    obtained from get(), try_get() and components(), for all entities, not
//    only the one being modified: emplace may reallocate the dense storage and
//    erase moves the last component into the freed slot.
//  - This holds even when the operation throws: emplace may have reallocated
//    before failing, so only the pool's observable state (size, contents) is
//    guaranteed to be rolled back, not the addresses of its components.
//  - Dense indices given to entity_at() and components() are invalidated too.
template<typename Component>
class ComponentPool final : public IComponentPool
{
private:
    std::vector<uint32_t> sparse;
    std::vector<entity_t> dense_entities;
    std::vector<Component> dense_components;
public:
    ComponentPool() = default;
    template<typename... Args>
    void emplace(entity_t entity, Args&&... args);
    bool contains(entity_t entity) const noexcept override;
    Component& get(entity_t entity) noexcept;
    const Component& get(entity_t entity) const noexcept;
    Component* try_get(entity_t entity) noexcept;
    const Component* try_get(entity_t entity) const noexcept;
    std::size_t size() const noexcept override;
    bool erase(entity_t entity) noexcept override;
    entity_t entity_at(std::size_t index) const;
    // Stockage dense : components()[i] appartient à entity_at(i).
    // Invalidé par toute modification structurelle (voir le contrat ci-dessus).
    std::span<Component> components() noexcept;
    std::span<const Component> components() const noexcept;
};

template<typename Component>
template<typename... Args>
void ComponentPool<Component>::emplace(entity_t entity, Args&&... args) {
    static_assert(std::is_nothrow_move_constructible_v<Component> ||
                  std::is_copy_constructible_v<Component>,
                  "emplace() requires a noexcept move constructor or a copy constructor");
    if (entity.index == UINT32_MAX) {
        throw std::out_of_range("Invalid entity");
    }
    if (entity.index < this->sparse.size() && this->sparse.at(entity.index) != UINT32_MAX) {
        throw std::logic_error("Component already exists");
    }

    const std::size_t pos = this->dense_entities.size();

    if (pos >= UINT32_MAX) {
        throw std::overflow_error("Pool is full");
    }

    try {
        this->dense_components.emplace_back(std::forward<Args>(args)...);
        this->dense_entities.push_back(entity);
        if (entity.index >= this->sparse.size()) {
            this->sparse.resize(entity.index + 1, UINT32_MAX);
        }
        this->sparse[entity.index] = static_cast<uint32_t>(pos);  // pos < UINT32_MAX vérifié plus haut
    } catch (...) {
        if (this->dense_components.size() > pos) {
            this->dense_components.pop_back();
        }
        if (this->dense_entities.size() > pos) {
            this->dense_entities.pop_back();
        }
        throw;
    }
}

template<typename Component>
bool ComponentPool<Component>::contains(entity_t entity) const noexcept {
    if (entity.index >= this->sparse.size()) { 
        return false;
    }
    const uint32_t pos = this->sparse[entity.index];

    return pos != UINT32_MAX && this->dense_entities[pos] == entity;
}

template<typename Component>
Component& ComponentPool<Component>::get(entity_t entity) noexcept {
    assert(this->contains(entity) && "Component does not exist");
    return this->dense_components[this->sparse[entity.index]];
}

template<typename Component>
const Component& ComponentPool<Component>::get(entity_t entity) const noexcept {
    assert(this->contains(entity) && "Component does not exist");
    return this->dense_components[this->sparse[entity.index]];
}

template<typename Component>
Component* ComponentPool<Component>::try_get(entity_t entity) noexcept {
    if (this->contains(entity)) {
        return &this->dense_components[this->sparse[entity.index]];
    }
    return nullptr;
}

template<typename Component>
const Component* ComponentPool<Component>::try_get(entity_t entity) const noexcept {
    if (this->contains(entity)) {
        return &this->dense_components[this->sparse[entity.index]];
    }
    return nullptr;
}

template<typename Component>
std::size_t ComponentPool<Component>::size() const noexcept {
    return this->dense_components.size();
}

template<typename Component>
bool ComponentPool<Component>::erase(entity_t entity) noexcept {
    static_assert(std::is_nothrow_move_assignable_v<Component>,
                  "erase() requires a noexcept move assignment");
    static_assert(std::is_nothrow_destructible_v<Component>,
                  "erase() requires a noexcept destructor");

    if (!this->contains(entity)) {
        return false;
    }
    const uint32_t pos = this->sparse[entity.index];
    const uint32_t pos_back = static_cast<uint32_t>(this->dense_entities.size() - 1);

    if (pos != pos_back) {
        const entity_t back = this->dense_entities[pos_back];
        this->dense_components[pos] = std::move(this->dense_components[pos_back]);
        this->dense_entities[pos] = back;
        this->sparse[back.index] = pos;
    }

    this->sparse[entity.index] = UINT32_MAX;
    this->dense_components.pop_back();
    this->dense_entities.pop_back();
    return true;
}

template<typename Component>
entity_t ComponentPool<Component>::entity_at(std::size_t index) const {
    assert(index < this->dense_entities.size() && "Invalid index");
    return this->dense_entities[index];
}

template<typename Component>
std::span<Component> ComponentPool<Component>::components() noexcept {
    return this->dense_components;
}

template<typename Component>
std::span<const Component> ComponentPool<Component>::components() const noexcept {
    return this->dense_components;
}

#endif
