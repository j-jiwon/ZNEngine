#pragma once

// Everything a scene usually needs, for .cpp files and for the app. Headers of the engine include only what they use.

#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Core/ZNPaths.h"
#include "ZNFramework/Core/ZNLog.h"
#include "ZNFramework/Core/ZNTimer.h"

#include "ZNFramework/Math/ZNPoint.h"
#include "ZNFramework/Math/ZNVector2.h"
#include "ZNFramework/Math/ZNVector3.h"
#include "ZNFramework/Math/ZNVector4.h"
#include "ZNFramework/Math/ZNMatrix2.h"
#include "ZNFramework/Math/ZNMatrix3.h"
#include "ZNFramework/Math/ZNMatrix4.h"
#include "ZNFramework/Math/ZNLinearTransform2.h"
#include "ZNFramework/Math/ZNLinearTransform3.h"
#include "ZNFramework/Math/ZNAffineTransform2.h"
#include "ZNFramework/Math/ZNAffineTransform3.h"
#include "ZNFramework/Math/ZNTransform.h"

#include "ZNFramework/Window/ZNInputDef.h"
#include "ZNFramework/Window/ZNWindow.h"

#include "ZNFramework/Application/ZNApplication.h"

#include "ZNFramework/Graphics/ModelData.h"
#include "ZNFramework/Graphics/Vertex.h"
#include "ZNFramework/Graphics/TextureType.h"
#include "ZNFramework/Graphics/ZNGraphicsDevice.h"
#include "ZNFramework/Graphics/ZNCommandQueue.h"
#include "ZNFramework/Graphics/ZNMesh.h"
#include "ZNFramework/Graphics/ZNShader.h"
#include "ZNFramework/Graphics/ZNTexture.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNCubeTexture.h"
#include "ZNFramework/Graphics/ZNMaterial.h"
#include "ZNFramework/Graphics/ZNModelLoader.h"
#include "ZNFramework/Graphics/ZNLight.h"
#include "ZNFramework/Graphics/ZNMeshFactory.h"
#include "ZNFramework/Graphics/ZNMaterialFactory.h"
#include "ZNFramework/Graphics/ZNGraphicsContext.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"

#include "ZNFramework/Scene/ZNCamera.h"
#include "ZNFramework/Scene/ZNScene.h"
#include "ZNFramework/Scene/ZNGameObject.h"
