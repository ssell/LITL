// -----------------------------------------------------------------------------------------
// [library.slang]
// Includes all commonly used LITL modules.
// -----------------------------------------------------------------------------------------

module library;

__exported import common;               // Common constants and utilities
__exported import input;                // Vertex input structures, push constants, etc.
__exported import textures;             // Predefined samplers, global texture table operations
__exported import lighting;             // Light structures and calculations, exports BRDF surface
__exported import clusters;             // Light cluster grid
__exported import gbuffer;              // Position reconstruction from depth and normal encoding