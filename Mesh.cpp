
#include "Mesh.h"

#include <cstddef>
#include <stdexcept>

Mesh::Mesh(
    const std::vector<Vertex>& vertices,
    const std::vector<std::uint32_t>& indices)
{
    if (vertices.empty() || indices.empty())
        throw std::runtime_error("Empty mesh");

    indexCount = static_cast<GLsizei>(indices.size());
    vertexCount = vertices.size();

    glGenVertexArrays(1, &VAO);
    glGenBuffers(1, &VBO);
    glGenBuffers(1, &EBO);

    glBindVertexArray(VAO);

    glBindBuffer(GL_ARRAY_BUFFER, VBO);
    glBufferData(
        GL_ARRAY_BUFFER,
        vertices.size() * sizeof(Vertex),
        vertices.data(),
        GL_STATIC_DRAW
    );

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, EBO);
    glBufferData(
        GL_ELEMENT_ARRAY_BUFFER,
        indices.size() * sizeof(std::uint32_t),
        indices.data(),
        GL_STATIC_DRAW
    );

    // Position
    glVertexAttribPointer(
        0, 3, GL_FLOAT, GL_FALSE,
        sizeof(Vertex),
        (void*)offsetof(Vertex, position)
    );
    glEnableVertexAttribArray(0);

    // Normal
    glVertexAttribPointer(
        1, 3, GL_FLOAT, GL_FALSE,
        sizeof(Vertex),
        (void*)offsetof(Vertex, normal)
    );
    glEnableVertexAttribArray(1);

    // Texture Coordinates
    glVertexAttribPointer(
        2, 2, GL_FLOAT, GL_FALSE,
        sizeof(Vertex),
        (void*)offsetof(Vertex, texCoord)
    );
    glEnableVertexAttribArray(2);


    // location 3: Joint Indices
    glVertexAttribIPointer(
        3,
        4,
        GL_UNSIGNED_INT,
        sizeof(Vertex),
        (void*)offsetof(Vertex, joints)
    );
    glEnableVertexAttribArray(3);

    // location 4: Joint Weights
    glVertexAttribPointer(
        4,
        4,
        GL_FLOAT,
        GL_FALSE,
        sizeof(Vertex),
        (void*)offsetof(Vertex, weights)
    );
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(5, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          (void*)offsetof(Vertex, eyeCoord));
    glEnableVertexAttribArray(5);


    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

Mesh::~Mesh()
{
    glDeleteBuffers(1,&expressionBuffer);
    glDeleteBuffers(3, morphBuffers);
    glDeleteBuffers(1, &EBO);
    glDeleteBuffers(1, &VBO);
    glDeleteVertexArrays(1, &VAO);
}

void Mesh::draw() const
{
    glBindVertexArray(VAO);
    if(!expressionBuffer) glVertexAttrib3f(9,0,0,0);
    for (GLuint i=0; i<3; ++i)
        if (!morphBuffers[i]) glVertexAttrib3f(6+i,0,0,0);

    glDrawElements(
        GL_TRIANGLES,
        indexCount,
        GL_UNSIGNED_INT,
        nullptr
    );

    glBindVertexArray(0);
}

bool Mesh::addShape(ark::Mask keys,const std::vector<glm::vec3>& deltas,bool binary) {
    if(deltas.size()!=vertexCount || keys.none()) return false;
    Shape shape;
    shape.keys=keys;
    shape.binary=binary;
    for(size_t i=0;i<vertexCount;i++)
        if(glm::dot(deltas[i],deltas[i])>1e-16f) shape.changes.push_back({i,deltas[i]});
    if(shape.changes.empty()) return false;
    shapes.push_back(std::move(shape));
    return true;
}

// Accumulate only affected vertices. A shared fallback shape is applied once.
void Mesh::blendShapes(const ark::Weights& values) {
    bool changed=false;
    for(auto& shape:shapes) {
        float value=0;
        for(int i=0;i<ark::Count;++i) if(shape.keys[i]) value=std::max(value,values[i]);
        if(shape.binary) value=value>=.5f?1.f:0.f;
        changed|=shape.weight!=value;
        shape.weight=value;
    }
    if(!changed) return;
    combined.assign(vertexCount,glm::vec3(0));
    for(const auto& shape:shapes) if(shape.weight>0)
        for(const auto& change:shape.changes)
            combined[change.vertex]+=change.delta*shape.weight;
    if(!expressionBuffer) {
        glGenBuffers(1,&expressionBuffer);
        glBindVertexArray(VAO);
        glBindBuffer(GL_ARRAY_BUFFER,expressionBuffer);
        glVertexAttribPointer(9,3,GL_FLOAT,GL_FALSE,sizeof(glm::vec3),nullptr);
        glEnableVertexAttribArray(9);
        glBindVertexArray(0);
    } else glBindBuffer(GL_ARRAY_BUFFER,expressionBuffer);
    glBufferData(GL_ARRAY_BUFFER,combined.size()*sizeof(glm::vec3),combined.data(),GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER,0);
}


void Mesh::uploadMorphs(const std::vector<glm::vec3>& blink,
                        const std::vector<glm::vec3>& mouth,
                        const std::vector<glm::vec3>& happy)
{
    const std::vector<glm::vec3>* channels[] = {&blink, &mouth, &happy};
    glBindVertexArray(VAO);
    for (GLuint i = 0; i < 3; ++i) {
        const auto& data = *channels[i];
        // Disabled attributes use the default (0,0,0) displacement.
        if (data.empty()) continue;
        if (data.size() != vertexCount) throw std::runtime_error("Invalid morph size");
        glGenBuffers(1, &morphBuffers[i]);
        glBindBuffer(GL_ARRAY_BUFFER, morphBuffers[i]);
        glBufferData(GL_ARRAY_BUFFER, data.size()*sizeof(glm::vec3), data.data(), GL_STATIC_DRAW);
        glVertexAttribPointer(6+i, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
        glEnableVertexAttribArray(6+i);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}
