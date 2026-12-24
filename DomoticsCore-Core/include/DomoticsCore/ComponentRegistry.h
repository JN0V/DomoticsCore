#pragma once

#include <vector>
#include <map>
#include <memory>
#include <algorithm>
#include <cstring>
#include "IComponent.h"
#include "ComponentConfig.h"
#include "Logger.h"
#include "EventBus.h"
#include "Events.h"
#include "FlightRecorder.h"

namespace DomoticsCore {
    class Core; // Forward declaration
}

namespace DomoticsCore {
namespace Components {

/**
 * Component registry for managing component lifecycle and dependencies
 * Handles registration, dependency resolution, and coordinated initialization
 */
class ComponentRegistry {
public:
    // Forward declaration of nested listener interface
    class IComponentLifecycleListener;

private:
    std::vector<std::unique_ptr<IComponent>> components;
    std::map<String, IComponent*> componentMap;
    std::vector<IComponent*> initializationOrder;
    // Registered after initializeAll(): begun on the next loopAll() (#394).
    std::vector<IComponent*> pendingStart;
    bool initialized = false;
    // Lifecycle listeners
    std::vector<IComponentLifecycleListener*> listeners;
    // Event bus for cross-component communication
    DomoticsCore::Utils::EventBus eventBus;
    // Core reference for automatic injection to components
    DomoticsCore::Core* core_ = nullptr;
    
    
public:
    /**
     * Register a component with the registry
     *
     * Before initializeAll() the component begins with the others, in
     * dependency order. After it (a component added once the system has
     * begun) the component is started late: it begins at the start of the
     * next loopAll(), then loops and shuts down like the others. A late
     * component that requires a component not registered is refused.
     *
     * @param component Unique pointer to component instance
     * @return true if registration successful, false if duplicate name or,
     *         once initialized, a required dependency is missing
     */
    bool registerComponent(std::unique_ptr<IComponent> component) {
        if (!component) {
            DLOG_E(LOG_CORE, "Cannot register null component");
            return false;
        }
        
        String name(component->metadata.name);
        if (componentMap.find(name) != componentMap.end()) {
            DLOG_E(LOG_CORE, "Component '%s' already registered", component->metadata.name);
            return false;
        }
        
        IComponent* ptr = component.get();

        if (initialized) {
            // Late registration: nothing will re-resolve the order, so a
            // missing required dependency is refused now, not at begin().
            for (const auto& dep : ptr->getDependencies()) {
                if (dep.required && componentMap.find(String(dep.name)) == componentMap.end()) {
                    DLOG_E(LOG_CORE, "Component '%s' refused: it depends on unregistered required component '%s'",
                           ptr->metadata.name, dep.name);
                    return false;
                }
            }
        }
        
        // Inject registry immediately for lazy Core access
        ptr->dc_setRegistry(this);
        
        componentMap[name] = ptr;
        components.push_back(std::move(component));
        
        DLOG_I(LOG_CORE, "Registered component: %s v%s", 
               ptr->metadata.name, ptr->metadata.version);
        if (initialized) {
            // Not begun here: this may run inside another component's loop()
            // while loopAll() walks initializationOrder.
            pendingStart.push_back(ptr);
            DLOG_I(LOG_CORE, "Component %s added after begin: it starts on the next loop", ptr->metadata.name);
        }
        // Notify listeners about addition
        for (auto* l : listeners) {
            if (l) l->onComponentAdded(ptr);
        }
        return true;
    }
    
    /**
     * Initialize all registered components in dependency order
     * @return ComponentStatus indicating overall initialization result
     */
    ComponentStatus initializeAll() {
        if (initialized) {
            DLOG_W(LOG_CORE, "Components already initialized");
            return ComponentStatus::Success;
        }
        
        // Every registered component begins below, late ones included.
        pendingStart.clear();

        // Resolve dependency order
        if (!resolveDependencies()) {
            DLOG_E(LOG_CORE, "Failed to resolve component dependencies");
            return ComponentStatus::DependencyError;
        }
        
        // Initialize components in dependency order
        uint16_t initIndex = 0;
        for (auto* component : initializationOrder) {
            ++initIndex;
            // Skip if already initialized (e.g., early init by System)
            if (component->getLastStatus() == ComponentStatus::Success && component->isActive()) {
                DLOG_I(LOG_CORE, "Component already initialized, skipping: %s", component->metadata.name);
                continue;
            }
            
            DLOG_I(LOG_CORE, "Initializing component: %s", component->metadata.name);
            // OBS-3: a death inside this begin() names the component, not "idle".
            FlightRecorder::instance().setPhase(static_cast<uint16_t>(FlightRecorder::PHASE_INIT | initIndex));
            
            // Provide framework services (EventBus, Core) to the component before begin()
            if (component) {
                component->dc_setEventBus(&eventBus);
                component->dc_setCore(core_);
            }

            ComponentStatus status = component->begin();
            if (status != ComponentStatus::Success) {
                DLOG_E(LOG_CORE, "Failed to initialize component %s: %s", 
                       component->metadata.name, statusToString(status));
                return status;
            }
            
            component->setActive(true);
            DLOG_I(LOG_CORE, "Component initialized: %s", component->metadata.name);

            // Publish component ready event
            const char* namePtr = component->metadata.name;
            eventBus.publish(Events::EVENT_COMPONENT_READY, namePtr);
        }

        initialized = true;
        DLOG_I(LOG_CORE, "All components initialized successfully (%zu components)", initializationOrder.size());

        // Publish system ready event.
        //
        // BUG-30: this passed `String("")`, which handed the bus an owning object
        // to byte-copy — the same defect as the seven in `Wifi.h`, and the eighth
        // site, found by the static_assert rather than by grep because it neither
        // spells `emit<String>` nor mentions a String-returning call. The payload
        // was empty and carried nothing, so there is nothing to convert to bytes:
        // the no-payload overload is what this always meant. Subscribers take
        // `const void*` and ignore it.
        eventBus.publish(Events::EVENT_SYSTEM_READY);

        // Post-initialization hooks for components
        for (auto* component : initializationOrder) {
            component->onComponentsReady(*this);
        }
        
        // v1.1: Late initialization hook - all components guaranteed available
        DLOG_D(LOG_CORE, "Calling afterAllComponentsReady() hooks...");
        for (auto* component : initializationOrder) {
            component->afterAllComponentsReady();
        }
        
        return ComponentStatus::Success;
    }
    
    /**
     * Call loop() on all active components
     */
    /** Name of the component at 1-based initialization index, or nullptr (phase marker decoding, OBS-3). */
    const char* componentNameAtInitIndex(size_t index1) const {
        if (index1 == 0 || index1 > initializationOrder.size()) return nullptr;
        return initializationOrder[index1 - 1]->metadata.name;
    }

    void loopAll() {
        if (!initialized) return;

        // Components added after initializeAll() begin before anyone loops.
        if (!pendingStart.empty()) startPending();
        
        // OBS-3: the phase marker names who was running when the device died.
        FlightRecorder& rec = FlightRecorder::instance();
        uint16_t index = 0;
        for (auto* component : initializationOrder) {
            ++index;
            if (component->isActive()) {
                rec.setPhase(index < FlightRecorder::PHASE_EVENT_DISPATCH ? index : FlightRecorder::PHASE_EVENT_DISPATCH - 1);
                component->loop();
            }
        }
        rec.setPhase(FlightRecorder::PHASE_EVENT_DISPATCH);
        eventBus.poll();
        rec.setPhase(FlightRecorder::PHASE_IDLE);
    }
    
    /**
     * Shutdown all components in reverse order
     */
    void shutdownAll() {
        if (!initialized) return;

        // Publish shutdown start event and dispatch immediately
        // so listeners can react before components are shut down. A backlog
        // of more than 8 events may sit ahead of it: drain, up to what the
        // queue can hold, as the per-component poll below does.
        eventBus.publish(Events::EVENT_SHUTDOWN_START);  // BUG-30: see EVENT_SYSTEM_READY above
        eventBus.poll(DomoticsCore::Utils::QueueCost::kMaxEntries);

        // Shutdown in reverse order
        for (auto it = initializationOrder.rbegin(); it != initializationOrder.rend(); ++it) {
            auto* component = *it;
            if (component->isActive()) {
                DLOG_I(LOG_CORE, "Shutting down component: %s", component->metadata.name);
                ComponentStatus status = component->shutdown();
                if (status != ComponentStatus::Success) {
                    DLOG_W(LOG_CORE, "Component %s shutdown warning: %s", 
                           component->metadata.name, statusToString(status));
                }
                // Deliver what this component published while shutting down
                // (e.g. HomeAssistant's offline and discovery withdrawals) now,
                // while the components shut later (MQTT) still listen: Core
                // clears its flag right after and nothing polls again. One
                // poll() handles 8 events and a device may withdraw more
                // entities than that: drain, up to what the queue can hold.
                eventBus.poll(DomoticsCore::Utils::QueueCost::kMaxEntries);
                // Clean up EventBus subscriptions for this component
                eventBus.unsubscribeOwner(component);
                component->setActive(false);
            }
        }
        
        pendingStart.clear();
        initialized = false;
        DLOG_I(LOG_CORE, "All components shut down");
    }

    /**
     * Remove a component by name at runtime. Will shutdown the component and notify listeners.
     */
    bool removeComponent(const String& name) {
        auto itMap = componentMap.find(name);
        if (itMap == componentMap.end()) return false;
        IComponent* comp = itMap->second;
        // Shutdown if active
        if (comp->isActive()) {
            DLOG_I(LOG_CORE, "Shutting down component (remove): %s", name.c_str());
            comp->shutdown();
            // Clean up EventBus subscriptions for this component
            eventBus.unsubscribeOwner(comp);
            comp->setActive(false);
        }
        // Notify listeners
        for (auto* l : listeners) {
            if (l) l->onComponentRemoved(comp);
        }
        // Erase from containers
        componentMap.erase(itMap);
        // Remove from the components waiting for their late start
        pendingStart.erase(std::remove(pendingStart.begin(), pendingStart.end(), comp), pendingStart.end());
        // Remove from initialization order
        initializationOrder.erase(std::remove(initializationOrder.begin(), initializationOrder.end(), comp), initializationOrder.end());
        initializationOrder.shrink_to_fit();
        // Remove from components vector
        for (auto it = components.begin(); it != components.end(); ++it) {
            if (it->get() == comp) {
                components.erase(it);
                components.shrink_to_fit();
                break;
            }
        }
        DLOG_I(LOG_CORE, "Component removed: %s", name.c_str());
        return true;
    }

    /**
     * Return raw pointers to all registered components.
     */
    std::vector<IComponent*> getAllComponents() const {
        std::vector<IComponent*> out;
        out.reserve(components.size());
        for (const auto& up : components) out.push_back(up.get());
        return out;
    }
    
    /**
     * Set Core reference for automatic injection to components
     * Called by Core before initializing components
     */
    void setCore(DomoticsCore::Core* core) {
        core_ = core;
    }

public:
    /**
     * Listener interface to observe component lifecycle events.
     */
    class IComponentLifecycleListener {
    public:
        virtual ~IComponentLifecycleListener() = default;
        virtual void onComponentAdded(IComponent* /*comp*/) {}
        virtual void onComponentRemoved(IComponent* /*comp*/) {}
    };

    void addListener(IComponentLifecycleListener* listener) {
        if (listener) listeners.push_back(listener);
    }
    
    void removeListener(IComponentLifecycleListener* listener) {
        listeners.erase(std::remove(listeners.begin(), listeners.end(), listener), listeners.end());
        listeners.shrink_to_fit();
    }
    
    /**
     * @brief Get the EventBus for event-driven orchestration
     */
    DomoticsCore::Utils::EventBus& getEventBus() {
        return eventBus;
    }
    
    /**
     * Get component by name
     * @param name Component name
     * @return Pointer to component or nullptr if not found
     */
    IComponent* getComponent(const String& name) {
        auto it = componentMap.find(name);
        return (it != componentMap.end()) ? it->second : nullptr;
    }
    
    /**
     * Get number of registered components
     * @return Component count
     */
    size_t getComponentCount() const {
        return components.size();
    }
    
    /**
     * Check if components are initialized
     * @return true if initialized, false otherwise
     */
    bool isInitialized() const {
        return initialized;
    }
    
    /**
     * Get Core reference for lazy injection
     * Used by IComponent::getCore() for lazy injection
     * @return Pointer to Core, or nullptr if not set
     */
    DomoticsCore::Core* getCore() const {
        return core_;
    }


private:
    /**
     * Begin the components registered after initializeAll(), dependencies
     * first, and append them to initializationOrder so that they loop and
     * shut down like the others. One added while these begin waits for the
     * next loop.
     */
    void startPending() {
        std::vector<IComponent*> batch;
        batch.swap(pendingStart);
        auto waiting = [&batch](const char* depName) {
            for (auto* c : batch) {
                if (c && strcmp(c->metadata.name, depName) == 0) return true;
            }
            return false;
        };
        bool progress = true;
        while (!batch.empty() && progress) {
            progress = false;
            for (size_t i = 0; i < batch.size(); ++i) {
                IComponent* component = batch[i];
                bool ready = true;
                for (const auto& dep : component->getDependencies()) {
                    if (waiting(dep.name)) { ready = false; break; }
                }
                if (!ready) continue;
                batch.erase(batch.begin() + i);
                progress = true;
                startLate(component);
                break;  // the batch changed: scan it again from the start
            }
        }
        for (auto* component : batch) {
            DLOG_E(LOG_CORE, "Component %s not started: circular dependency among components added after begin",
                   component->metadata.name);
        }
    }

    void startLate(IComponent* component) {
        initializationOrder.push_back(component);
        DLOG_I(LOG_CORE, "Initializing component (added after begin): %s", component->metadata.name);
        FlightRecorder::instance().setPhase(static_cast<uint16_t>(FlightRecorder::PHASE_INIT | initializationOrder.size()));
        component->dc_setEventBus(&eventBus);
        component->dc_setCore(core_);
        ComponentStatus status = component->begin();
        if (status != ComponentStatus::Success) {
            DLOG_E(LOG_CORE, "Failed to initialize component %s: %s",
                   component->metadata.name, statusToString(status));
            return;
        }
        component->setActive(true);
        DLOG_I(LOG_CORE, "Component initialized: %s", component->metadata.name);
        const char* namePtr = component->metadata.name;
        eventBus.publish(Events::EVENT_COMPONENT_READY, namePtr);
        component->onComponentsReady(*this);
        component->afterAllComponentsReady();
    }

    /**
     * Resolve component dependencies using topological sort
     * @return true if dependencies resolved successfully, false if circular dependency
     */
    bool resolveDependencies() {
        initializationOrder.clear();
        std::map<String, int> inDegree;
        std::map<String, std::vector<String>> dependents;
        
        // Initialize in-degree count
        for (const auto& comp : components) {
            String name = comp->metadata.name;
            inDegree[name] = 0;
            dependents[name] = {};
        }
        
        // Build dependency graph
        for (const auto& comp : components) {
            String name = comp->metadata.name;
            auto deps = comp->getDependencies();
            
            for (const auto& dep : deps) {
                String depName(dep.name);
                if (componentMap.find(depName) == componentMap.end()) {
                    if (dep.required) {
                        DLOG_E(LOG_CORE, "Component '%s' depends on unregistered required component '%s'", 
                               name.c_str(), dep.name);
                        return false;
                    } else {
                        DLOG_I(LOG_CORE, "Component '%s' optional dependency '%s' not available (OK)", 
                               name.c_str(), dep.name);
                        continue;  // Skip optional missing dependency
                    }
                }
                
                dependents[depName].push_back(name);
                inDegree[name]++;
            }
        }
        
        // Topological sort using Kahn's algorithm
        std::vector<String> queue;
        for (const auto& pair : inDegree) {
            if (pair.second == 0) {
                queue.push_back(pair.first);
            }
        }
        
        while (!queue.empty()) {
            String current = queue.back();
            queue.pop_back();
            
            initializationOrder.push_back(componentMap[current]);
            
            for (const String& dependent : dependents[current]) {
                inDegree[dependent]--;
                if (inDegree[dependent] == 0) {
                    queue.push_back(dependent);
                }
            }
        }
        
        // Check for circular dependencies
        if (initializationOrder.size() != components.size()) {
            DLOG_E(LOG_CORE, "Circular dependency detected in components");
            return false;
        }
        
        return true;
    }
};

} // namespace Components
} // namespace DomoticsCore
