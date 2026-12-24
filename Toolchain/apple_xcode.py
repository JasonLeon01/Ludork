from __future__ import annotations

import hashlib
import pathlib
import plistlib
import re
import unicodedata
import xml.etree.ElementTree as ET

from .packaging_metadata import PackageMetadata
from .packaging_names import artifact_name
from .path_utils import is_link


_FILE_TYPES = {
    ".c": "sourcecode.c.c",
    ".cpp": "sourcecode.cpp.cpp",
    ".h": "sourcecode.c.h",
    ".hpp": "sourcecode.cpp.h",
    ".icns": "image.icns",
    ".m": "sourcecode.c.objc",
    ".mm": "sourcecode.cpp.objcpp",
    ".plist": "text.plist.xml",
    ".png": "image.png",
    ".sh": "text.script.sh",
}


def macos_bundle_identifier(app_name: str) -> str:
    slug = re.sub(r"[^a-z0-9]+", "-", app_name.lower()).strip("-")
    return f"com.ludork.game.{slug or 'main'}"


def ios_bundle_identifier(team_id: str, game_name: str) -> str:
    ascii_name = unicodedata.normalize("NFKD", game_name).encode("ascii", "ignore").decode("ascii").lower()
    slug = re.sub(r"[^a-z0-9]+", "-", ascii_name).strip("-")[:40] or "game"
    digest = hashlib.sha256(game_name.encode("utf-8")).hexdigest()[:10]
    team = team_id.lower() if team_id else "$(DEVELOPMENT_TEAM:lower:default=local)"
    return f"com.ludork.{team}.{slug}.{digest}"


def _info_plist(metadata: PackageMetadata) -> dict[str, object]:
    return {
        "CFBundleDevelopmentRegion": "en",
        "CFBundleDisplayName": metadata.display_name,
        "CFBundleInfoDictionaryVersion": "6.0",
        "CFBundleName": metadata.display_name,
        "CFBundlePackageType": "APPL",
        "CFBundleShortVersionString": metadata.version,
        "CFBundleVersion": metadata.apple_build_version,
        "NSHighResolutionCapable": True,
    }


def macos_info_plist(metadata: PackageMetadata) -> dict[str, object]:
    return _info_plist(metadata) | {
        "CFBundleExecutable": "Main",
        "CFBundleIdentifier": macos_bundle_identifier(metadata.app_name),
        "CFBundleIconFile": "AppIcon",
        "LSMinimumSystemVersion": "13.3",
    }


def _ios_info_plist(metadata: PackageMetadata) -> dict[str, object]:
    return _info_plist(metadata) | {
        "LSRequiresIPhoneOS": True,
        "CFBundleIconFiles": ["AppIcon"],
        "UILaunchScreen": {},
        "UIApplicationSceneManifest": {
            "UIApplicationSupportsMultipleScenes": False,
            "UISceneConfigurations": {
                "UIWindowSceneSessionRoleApplication": [{
                    "UISceneConfigurationName": "Ludork",
                    "UISceneDelegateClassName": "LudorkSceneDelegate",
                }],
            },
        },
        "UIRequiredDeviceCapabilities": ["arm64"],
        "UIRequiresFullScreen": True,
        "UISupportedInterfaceOrientations": [
            "UIInterfaceOrientationLandscapeLeft",
            "UIInterfaceOrientationLandscapeRight",
        ],
    }


def _build_settings(metadata: PackageMetadata, ios: bool) -> dict[str, str]:
    sdk = "iphoneos" if ios else "macosx"
    settings = {
        "ARCHS": "arm64",
        "SDKROOT": sdk,
        "SUPPORTED_PLATFORMS": sdk,
        "PRODUCT_NAME": artifact_name(metadata.app_name).replace("$", "$$"),
        "MARKETING_VERSION": metadata.version,
        "CURRENT_PROJECT_VERSION": metadata.apple_build_version,
        "INFOPLIST_FILE": "Info.plist",
        "CODE_SIGN_STYLE": "Automatic",
        "ENABLE_DEBUG_DYLIB": "NO",
        "ENABLE_USER_SCRIPT_SANDBOXING": "NO",
        "ALWAYS_SEARCH_USER_PATHS": "NO",
        "CLANG_CXX_LANGUAGE_STANDARD": "c++20",
    }
    if ios:
        settings.update({
            "IPHONEOS_DEPLOYMENT_TARGET": "16.3",
            "TARGETED_DEVICE_FAMILY": "1",
            "SUPPORTS_MACCATALYST": "NO",
            "PRODUCT_BUNDLE_IDENTIFIER": ios_bundle_identifier("", metadata.app_name),
        })
    else:
        settings.update({
            "MACOSX_DEPLOYMENT_TARGET": "13.3",
            "EXECUTABLE_NAME": "Main",
            "PRODUCT_BUNDLE_IDENTIFIER": macos_bundle_identifier(metadata.app_name),
        })
    return settings


def _write_scheme(project: pathlib.Path, target: str, product: str) -> None:
    scheme = ET.Element("Scheme", version="1.7")
    build = ET.SubElement(scheme, "BuildAction", parallelizeBuildables="YES", buildImplicitDependencies="YES")
    entry = ET.SubElement(ET.SubElement(build, "BuildActionEntries"), "BuildActionEntry",
                          buildForTesting="YES", buildForRunning="YES", buildForProfiling="YES",
                          buildForArchiving="YES", buildForAnalyzing="YES")
    reference = {
        "BuildableIdentifier": "primary",
        "BlueprintIdentifier": target,
        "BuildableName": product,
        "BlueprintName": "Main",
        "ReferencedContainer": "container:Main.xcodeproj",
    }
    ET.SubElement(entry, "BuildableReference", reference)
    ET.SubElement(scheme, "TestAction", buildConfiguration="Debug")
    launch = ET.SubElement(scheme, "LaunchAction", buildConfiguration="Debug",
                           selectedDebuggerIdentifier="Xcode.DebuggerFoundation.Debugger.LLDB",
                           selectedLauncherIdentifier="Xcode.DebuggerFoundation.Launcher.LLDB",
                           launchStyle="0", useCustomWorkingDirectory="NO")
    profile = ET.SubElement(scheme, "ProfileAction", buildConfiguration="Release")
    for action in (launch, profile):
        runnable = ET.SubElement(action, "BuildableProductRunnable", runnableDebuggingMode="0")
        ET.SubElement(runnable, "BuildableReference", reference)
    ET.SubElement(scheme, "AnalyzeAction", buildConfiguration="Debug")
    ET.SubElement(scheme, "ArchiveAction", buildConfiguration="Release", revealArchiveInOrganizer="YES")
    directory = project / "xcshareddata" / "xcschemes"
    directory.mkdir(parents=True, exist_ok=True)
    ET.indent(scheme)
    ET.ElementTree(scheme).write(directory / "Main.xcscheme", encoding="utf-8", xml_declaration=True)


def write_project(root: pathlib.Path, platform: str, metadata: PackageMetadata) -> None:
    if platform not in ("macos", "ios"):
        raise ValueError(f"Unknown Apple platform: {platform}")
    ios = platform == "ios"
    info = _ios_info_plist(metadata) if ios else macos_info_plist(metadata)
    if not ios:
        info["LSApplicationCategoryType"] = "public.app-category.games"
    display_name = metadata.display_name.replace("$", "$$")
    info.update({
        "CFBundleName": display_name,
        "CFBundleDisplayName": display_name,
        "CFBundleExecutable": "$(EXECUTABLE_NAME)",
        "CFBundleIdentifier": "$(PRODUCT_BUNDLE_IDENTIFIER)",
        "CFBundleShortVersionString": "$(MARKETING_VERSION)",
        "CFBundleVersion": "$(CURRENT_PROJECT_VERSION)",
    })
    (root / "Info.plist").write_bytes(plistlib.dumps(info))
    objects = {}

    def add(kind: str, key: str, **fields: object) -> str:
        identifier = hashlib.sha256(f"{kind}:{key}".encode("utf-8")).hexdigest()[:24].upper()
        objects[identifier] = {"isa": kind, **fields}
        return identifier

    def source(path: pathlib.Path) -> str:
        key = path.relative_to(root).as_posix()
        folder = path.is_dir()
        if folder and key not in ("Engine/ThirdParty", "Resources") and not is_link(path):
            children = [source(child) for child in sorted(path.iterdir())]
            return add("PBXGroup", key, children=children, path=path.name, sourceTree="<group>")
        return add("PBXFileReference", key, path=path.name, sourceTree="<group>",
                   lastKnownFileType="folder" if folder else _FILE_TYPES.get(path.suffix, "text"))

    def configurations(owner: str, settings: dict[str, str]) -> str:
        items = [add("XCBuildConfiguration", f"{owner}:{name}", name=name, buildSettings=settings)
                 for name in ("Debug", "Release")]
        return add("XCConfigurationList", owner, buildConfigurations=items,
                   defaultConfigurationIsVisible="0", defaultConfigurationName="Release")

    product = artifact_name(metadata.app_name) + ".app"
    application = add("PBXFileReference", "Main.app", path=product, explicitFileType="wrapper.application",
                      includeInIndex="0", sourceTree="BUILT_PRODUCTS_DIR")
    products = add("PBXGroup", "Products", name="Products", children=[application], sourceTree="<group>")
    files = [source(path) for path in sorted(root.iterdir()) if path.name != "Main.xcodeproj"]
    group = add("PBXGroup", "Main", children=[*files, products], sourceTree="<group>")
    phase = add("PBXShellScriptBuildPhase", "CMake", name="Build with CMake", files=[],
                buildActionMask="2147483647", runOnlyForDeploymentPostprocessing="0", alwaysOutOfDate="1",
                inputPaths=["$(SRCROOT)/Build.sh"], outputPaths=["$(TARGET_BUILD_DIR)/$(EXECUTABLE_PATH)"],
                shellPath="/bin/sh", shellScript='exec /bin/sh "$SRCROOT/Build.sh"', showEnvVarsInLog="0")
    target = add("PBXNativeTarget", "Main", name="Main", productName="Main",
                 productType="com.apple.product-type.application", productReference=application,
                 buildConfigurationList=configurations("Main", _build_settings(metadata, ios)),
                 buildPhases=[phase], buildRules=[], dependencies=[])
    project = add("PBXProject", "Main", buildConfigurationList=configurations("Project", {}),
                  compatibilityVersion="Xcode 14.0", developmentRegion="en", knownRegions=["en", "Base"],
                  mainGroup=group, productRefGroup=products, projectDirPath="", projectRoot="", targets=[target])
    document = {
        "archiveVersion": "1",
        "objectVersion": "56",
        "classes": {},
        "objects": objects,
        "rootObject": project,
    }
    directory = root / "Main.xcodeproj"
    directory.mkdir(exist_ok=True)
    (directory / "project.pbxproj").write_bytes(plistlib.dumps(document, sort_keys=False))
    _write_scheme(directory, target, product)
