#ifndef LITL_MATH_GEOMETRY_MESH_H__
#define LITL_MATH_GEOMETRY_MESH_H__

#include <type_traits>
#include <optional>
#include <span>
#include <vector>

#include "litl-core/api.hpp"
#include "litl-core/math/bounds/aabb.hpp"
#include "litl-core/math/geometry/submesh.hpp"
#include "litl-core/math/geometry/vertex.hpp"
#include "litl-core/math/geometry/meshWinding.hpp"
#include "litl-core/math/geometry/tools/triangulate.hpp"

namespace litl
{
    /// <summary>
    /// A geometric mesh, which is the intermediate data representation of a full mesh object.
    /// </summary>
    struct GeoMesh
    {
        enum class ErrorCode : uint32_t
        {
            None = 0u,
            MissingSubmesh = 1u,
            InvalidSubmeshRange = 2u,
            InvalidSubmeshCoverage = 3u,
            InvalidSubmeshIndex = 4u
        };

        /// <summary>
        /// Clears all of the buffers.
        /// </summary>
        LITL_API void clear() noexcept;

        /// <summary>
        /// Returns the number of vertices in the mesh.
        /// </summary>
        [[nodiscard]] LITL_API size_t vertexCount() const noexcept;

        /// <summary>
        /// Returns the number of indices in the mesh.
        /// </summary>
        [[nodiscard]] LITL_API size_t indexCount() const noexcept;

        /// <summary>
        /// Returns the number of faces in the mesh.
        /// </summary>
        [[nodiscard]] LITL_API size_t faceCount() const noexcept;

        /// <summary>
        /// Returns the number of submeshes in the mesh.
        /// </summary>
        [[nodiscard]] LITL_API size_t submeshCount() const noexcept;

        /// <summary>
        /// Returns a read-only span of the mesh vertices.
        /// </summary>
        [[nodiscard]] LITL_API std::span<Vertex const> getVertices() const noexcept;

        /// <summary>
        /// Returns a modifiable vector of the mesh vertices.
        /// If the vertices are modified, it is up to the caller to ensure indices and bounds also remain valid.
        /// </summary>
        [[nodiscard]] LITL_API std::vector<Vertex>& getVertices() noexcept;

        /// <summary>
        /// Returns a read-only span of the mesh indices.
        /// </summary>
        [[nodiscard]] LITL_API std::span<uint32_t const> getIndices() const noexcept;

        /// <summary>
        /// Returns a modifiable vector of the mesh indices.
        /// If the indices are modified, it is up to the caller to ensure that vertices and face counts also remain valid.
        /// </summary>
        [[nodiscard]] LITL_API std::vector<uint32_t>& getIndices() noexcept;

        /// <summary>
        /// Returns a read-only span of the mesh "indices-per-face" values.
        /// </summary>
        [[nodiscard]] LITL_API std::span<uint32_t const> getFaceIndexCounts() const noexcept;

        /// <summary>
        /// Returns a modifiable vector of the mesh "indices-per-face" values.
        /// If the face counts are modified, it is up to the caller to ensure that the indices also remain valid.
        /// </summary>
        [[nodiscard]] LITL_API std::vector<uint32_t>& getFaceIndexCounts() noexcept;

        /// <summary>
        /// Returns a read-only span of the material slots for each face.
        /// </summary>
        [[nodiscard]] LITL_API std::span<uint32_t const> getFaceMaterialSlots() const noexcept;

        /// <summary>
        /// Returns a modifiable vector of the material slots for each face.
        /// </summary>
        [[nodiscard]] LITL_API std::vector<uint32_t>& getFaceMaterialSlots() noexcept;

        /// <summary>
        /// Returns a read-only span of submeshes.
        /// </summary>
        [[nodiscard]] LITL_API std::span<Submesh const> getSubmeshes() const noexcept;

        /// <summary>
        /// Returns a modifiable vector of submeshes.
        /// </summary>
        [[nodiscard]] LITL_API std::vector<Submesh>& getSubmeshes() noexcept;
        
        /// <summary>
        /// Sets the vertices in the mesh.
        /// If the vertices are modified, it is up to the caller to ensure indices and bounds also remain valid.
        /// </summary>
        LITL_API void setVertices(std::span<Vertex const> vertices) noexcept;

        /// <summary>
        /// Sets the vertices in the mesh.
        /// If the vertices are modified, it is up to the caller to ensure indices and bounds also remain valid.
        /// </summary>
        LITL_API void setVertices(std::span<std::byte const> bytes) noexcept;

        /// <summary>
        /// Sets the indices in the mesh from a raw byte blob.
        /// If the indices are modified, it is up to the caller to ensure that vertices and face counts also remain valid.
        /// </summary>
        LITL_API void setIndices(std::span<uint32_t const> indices) noexcept;

        /// <summary>
        /// Sets the indices in the mesh from a raw byte blob.
        /// If the indices are modified, it is up to the caller to ensure that vertices and face counts also remain valid.
        /// </summary>
        LITL_API void setIndices(std::span<std::byte const> bytes) noexcept;

        /// <summary>
        /// Sets the "indices-per-face" values for the mesh.
        /// If the face counts are modified, it is up to the caller to ensure that the indices also remain valid.
        /// </summary>
        LITL_API void setFaceIndexCounts(std::span<uint32_t const> faceIndexCounts) noexcept;

        /// <summary>
        /// Sets all face index counts to the same value (for example set to 3 if all mesh faces are triangles).
        /// </summary>
        LITL_API void setAllFaceIndexCounts(uint32_t count) noexcept;

        /// <summary>
        /// Sets all faces to the default material slot of 0.
        /// Some mesh actions, such as triangulation, expect there to be a valid material slot for each face.
        /// </summary>
        LITL_API void setFaceDefaultMaterialSlots() noexcept;

        /// <summary>
        /// Sets the submeshes in the mesh.
        /// </summary>
        LITL_API void setSubmeshes(std::span<Submesh const> submeshes) noexcept;

        /// <summary>
        /// Sets the submeshes in the mesh from a raw byte blob.
        /// </summary>
        LITL_API void setSubmeshes(std::span<std::byte const> bytes) noexcept;

        /// <summary>
        /// Returns the AABB that encapsulates the mesh.
        /// Note: this can drift out-of-sync if vertices are modified without calling recalculateBounds or setBoundsMinMax after.
        /// </summary>
        [[nodiscard]] LITL_API bounds::AABB const& getBounds() const noexcept;

        /// <summary>
        /// Returns the AABB encapsulating the specified submesh.
        /// Note: this can drift out-of-sync if vertices are modified without calling recalculateSubmeshBounds or finalizeSubmeshes.
        /// </summary>
        [[nodiscard]] LITL_API std::optional<bounds::AABB> getSubmeshBounds(uint32_t submeshIndex) const noexcept;

        /// <summary>
        /// Traverses all vertices and recalculates the bounding AABB.
        /// </summary>
        LITL_API void recalculateBounds() noexcept;

        /// <summary>
        /// Traverse all vertices for the specified submesh and calculates its individual AABB.
        /// </summary>
        [[nodiscard]] LITL_API bool recalculateSubmeshBounds(uint32_t submeshIndex, ErrorCode& error) noexcept;

        /// <summary>
        /// Sets the bounding AABB min/max points.
        /// </summary>
        LITL_API void setBoundsMinMax(vec3 minPoint, vec3 maxPoint) noexcept;

        /// <summary>
        /// Recalculates and modifies the mesh in-place such that the "faceIndexCount" for every face is 3.
        /// This triangulation implementation is winding independent in such that it uses the winding of the first face.
        /// Note this will attempt to re-triangulate on each call and does not store any "already triangulated" flags.
        /// </summary>
        LITL_API MeshTriangulationReport triangulate() noexcept;

        /// <summary>
        /// Do all vertices have non-zero normals?
        /// Note that this potentially has to check all vertices, so either save the result or refrain from using.
        /// </summary>
        [[nodiscard]] LITL_API bool hasNormals() const noexcept;

        /// <summary>
        /// Recalculates all vertex normals. This assumes the indices are in our internal clockwise winding order.
        /// </summary>
        /// <param name="fast">If true, normals are weighted based on face size. If false, normals are weighted based on face angles which is more accurate.</param>
        LITL_API void recalulateNormals(bool fast) noexcept;

        /// <summary>
        /// Are there any texcoords not at the origin?
        /// Note that this potentially has to check all vertices, so either save the result or refrain from using.
        /// </summary>
        [[nodiscard]] LITL_API bool hasTexcoords() const noexcept;

        /// <summary>
        /// Returns the current set/known winding of the indices.
        /// </summary>
        /// <returns></returns>
        LITL_API MeshWinding getWinding() const noexcept;

        /// <summary>
        /// Modifies the mesh so that its indices are stored in a clockwise manner.
        /// If they are already are clockwise then no further action is taken.
        /// </summary>
        LITL_API void ensureClockwiseWinding() noexcept;

        /// <summary>
        /// Directly sets the winding flag but does not modify any indices.
        /// </summary>
        LITL_API void setWindingOrder(MeshWinding winding) noexcept;

        /// <summary>
        /// Negates the z-values in the vertex positions and normals.
        /// Used for meshes that were authored for a right-handed system and are being converted to our internal left-handed system.
        /// </summary>
        LITL_API void negateZValues() noexcept;

        /// <summary>
        /// Flips the texcoord .v component.
        /// Some mesh formats author such that the texcoord origin is bottom-left, while others use a top-left origin.
        /// This assumes all .v coordinate values are on the range [0, 1].
        /// </summary>
        LITL_API void flipTexcoordV() noexcept;

        [[nodiscard]] LITL_API static bool validateSubmeshes(std::span<Submesh const> submeshes, uint32_t indexCount, ErrorCode& error) noexcept;

        [[nodiscard]] LITL_API bool validateSubmeshes(ErrorCode& error) const noexcept;

        /// <summary>
        /// Ensures there is at least one submesh.
        /// </summary>
        [[nodiscard]] LITL_API bool finalizeSubmeshes(ErrorCode& error) noexcept;

        /// <summary>
        /// Shrinks the CPU memory to fit the actual buffer sizes.
        /// Particularly during import the buffers are oversized to avoid re-allocations.
        /// </summary>
        LITL_API void shrinkToFit() noexcept;

    private:

        bounds::AABB m_bounds{};

        /// <summary>
        /// The distinct unique vertices within the mask. An individual vertex may be reused among multiple faces.
        /// </summary>
        std::vector<Vertex> m_vertices;

        /// <summary>
        /// The indices comprising each face of the mesh. The number of indices per face is stored in the faceIndexCount vector.
        /// </summary>
        std::vector<uint32_t> m_indices;

        /// <summary>
        /// Each index is a face, and the value is the number of vertices in the face.
        /// For example, a mesh composed of 3 triangles and 1 quad may look like [3,3,3,4].
        /// </summary>
        std::vector<uint32_t> m_faceIndexCounts;

        /// <summary>
        /// Material slot associated with each individual face.
        /// Parallel to m_faceIndexCounts, where each index references the same face between the two vectors.
        /// The value of constants::uint32_null_index is used if no material is assigned.
        /// </summary>
        std::vector<uint32_t> m_faceMaterialSlots;

        /// <summary>
        /// All submeshes in the mesh.
        /// </summary>
        std::vector<Submesh> m_submeshes;

        /// <summary>
        /// The winding of the indices in the mesh.
        /// </summary>
        MeshWinding m_winding { MeshWinding::Unknown };
    };
}

#endif