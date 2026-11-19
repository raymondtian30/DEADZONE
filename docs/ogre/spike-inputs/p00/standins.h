// Included after the S25 upload and OGRE headers.
static Ogre::SceneNode* standin(Ogre::SceneManager* scene, const char* path,
                                const char* material, Ogre::Vector3 position, bool casts) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error(path);
    auto* object = scene->createManualObject();
    object->begin(material, Ogre::OT_TRIANGLE_LIST);
    unsigned count = 0;
    float v[6];
    while (file.read(reinterpret_cast<char*>(v), sizeof(v))) {
        object->position(v[0], v[1], v[2]);
        object->normal(v[3], v[4], v[5]);
        object->index(count++);
    }
    if (!file.eof() || file.gcount() || !count || count % 3 || count >= 65536)
        throw std::runtime_error("invalid stand-in triangle stream");
    object->end();
    object->setCastShadows(casts);
    auto* node = scene->getRootSceneNode()->createChildSceneNode();
    node->setPosition(position);
    node->setScale(100, 100, 100);
    node->attachObject(object);
    std::cout << "STANDIN " << path << " triangles " << count / 3 << std::endl;
    return node;
}
