#ifndef LITL_ECS_DESCRIBE_COMPONENT_H__
#define LITL_ECS_DESCRIBE_COMPONENT_H__

#include "litl-core/reflection.hpp"
#include "litl-ecs/register.hpp"

/// <summary>
/// Describes and registers a component, so that it can be shown in the inspector and saved to files. Used outside of any namespace, and after the type:
/// 
///     LITL_DESCRIBE_COMPONENT(litl::Lamp,
///         LITL_FIELD(intensity, { .min = 0.0f, .unit = "cd" }),
///         LITL_PROPERTY("angle", getAngle, setAngle),
///         LITL_SKIP(cachedValue));
/// 
/// See LITL_DESCRIBE for what can be in the description. The alternatives are:
/// 
///     - LITL_REGISTER_COMPONENT, for components that are only used internally and so need no description
///     - LITL_DESCRIBE, for types that are not a component, such as a struct that is a field of one
/// 
/// To be found by name, the component must also be in the list of registerEngineComponents or GameModule::registerComponents.
/// </summary>
#define LITL_DESCRIBE_COMPONENT(Type, ...) \
    LITL_DESCRIBE(Type, __VA_ARGS__); \
    LITL_REGISTER_COMPONENT(Type)

#endif
