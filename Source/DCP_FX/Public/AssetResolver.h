// Copyright DCP. All Rights Reserved.
//
// AssetResolver — wraps the three-tier fallback pathfinding for UE runtime.
//
// When an asset reference is broken (null UObject, missing .uasset on disk),
// this utility attempts resolution through the same chain as resolve-asset.sh:
//   Tier 1 → local cache check
//   Tier 2 → Perforce `p4 where` query
//   Tier 3 → credential request signal
//
// On success, the asset can be loaded via FSoftObjectPath.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AssetResolver.generated.h"

UENUM(BlueprintType)
enum class EAssetResolutionTier : uint8
{
    /** Asset resolved from local filesystem directly. */
    Direct       = 0,
    /** Resolved from the local cache index. */
    Cache        = 1,
    /** Resolved via Perforce `p4 where`. */
    Perforce     = 2,
    /** Credentials required — p4 login needed. */
    NeedsCredential = 3,
    /** Unrecoverable — asset not found anywhere. */
    Failed       = 255
};

USTRUCT(BlueprintType)
struct FAssetResolutionResult
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly)
    bool bFound = false;

    UPROPERTY(BlueprintReadOnly)
    EAssetResolutionTier Tier = EAssetResolutionTier::Failed;

    UPROPERTY(BlueprintReadOnly)
    FString ResolvedPath;

    UPROPERTY(BlueprintReadOnly)
    FString ErrorMessage;

    UPROPERTY(BlueprintReadOnly)
    FString ActionHint;
};

/**
 * Static utility for resolving missing assets through the
 * cache → p4 → credential fallback chain.
 *
 * Designed to be called from error-recovery code paths
 * (null asset checks, failed FSoftObjectPath resolves).
 */
UCLASS()
class DCP_FX_API UAssetResolver : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    /**
     * Attempt to resolve a missing asset path.
     *
     * @param RelPath   Project-relative path, e.g. "Content/VFX/Magma/NS_MagmaFluid.uasset"
     * @param bSync     If true, run `p4 sync -f` after resolving.
     * @return          Resolution result with tier and resolved absolute path.
     */
    UFUNCTION(BlueprintCallable, Category = "DCP|AssetResolver")
    static FAssetResolutionResult ResolveAsset(
        const FString& RelPath,
        bool bSync = false
    );

    /**
     * Attempt `p4 login` with the provided password.
     * Call this after receiving NeedsCredential tier.
     *
     * @param Password  Perforce password (P4PASSWD).
     * @return          True if login succeeded.
     */
    UFUNCTION(BlueprintCallable, Category = "DCP|AssetResolver")
    static bool SubmitP4Credential(const FString& Password);

    /**
     * Load a UObject from a resolved path, falling back through
     * the full resolution chain if the object is null.
     *
     * @param Path      Soft object path to attempt loading.
     * @param OutTier   [out] Which tier ultimately provided the asset.
     * @return          Loaded UObject, or nullptr on failure.
     */
    UFUNCTION(BlueprintCallable, Category = "DCP|AssetResolver")
    static UObject* LoadAssetWithFallback(
        const FSoftObjectPath& Path,
        EAssetResolutionTier& OutTier
    );

private:
    /** Read the local cache index (~/.hermes/cache/assets.lock). */
    static bool LookupCache(const FString& RelPath, FString& OutAbsPath);

    /** Invoke `p4 where` for the given depot path. */
    static bool QueryPerforce(const FString& RelPath, FString& OutAbsPath, FString& OutError);

    /** Construct the depot path from a project-relative path. */
    static FString MakeDepotPath(const FString& RelPath);

    /** Cache base directory. */
    static const TCHAR* CacheDir() { return TEXT("~/.hermes/cache"); }

    /** Perforce depot root for this project. */
    static const TCHAR* DepotRoot() { return TEXT("//DCP/FX"); }
};
