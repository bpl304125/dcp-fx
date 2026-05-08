// Copyright DCP. All Rights Reserved.

#include "AssetResolver.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "Engine/AssetManager.h"
#include "UObject/SoftObjectPath.h"

// ═══════════════════════════════════════════════════════════════
//  Internal helpers
// ═══════════════════════════════════════════════════════════════

namespace
{
    /** Run a command and capture stdout.  Returns true on zero exit. */
    bool RunCommand(const FString& Command, FString& OutStdout, int32* OutExitCode = nullptr)
    {
        void* ReadPipe  = nullptr;
        void* WritePipe = nullptr;
        FPlatformProcess::CreatePipe(ReadPipe, WritePipe);

        FProcHandle Proc = FPlatformProcess::CreateProc(
            nullptr,                        // application (uses shell)
            const_cast<TCHAR*>(*Command),
            false,                          // bLaunchDetached
            true,                           // bLaunchHidden
            true,                           // bLaunchReallyHidden
            nullptr,                        // OutProcessID
            0,                              // PriorityModifier
            nullptr,                        // OptionalWorkingDirectory
            WritePipe,                      // PipeWriteChild
            ReadPipe                        // PipeReadChild
        );

        if (!Proc.IsValid())
        {
            FPlatformProcess::ClosePipe(ReadPipe, WritePipe);
            return false;
        }

        // Read output until process exits.
        FString Output;
        while (FPlatformProcess::IsProcRunning(Proc))
        {
            Output += FPlatformProcess::ReadPipe(ReadPipe);
            FPlatformProcess::Sleep(0.01f);
        }
        Output += FPlatformProcess::ReadPipe(ReadPipe);  // drain remainder

        int32 ExitCode = 0;
        FPlatformProcess::GetProcReturnCode(Proc, &ExitCode);
        FPlatformProcess::CloseProc(Proc);
        FPlatformProcess::ClosePipe(ReadPipe, WritePipe);

        OutStdout = Output.TrimStartAndEnd();
        if (OutExitCode) { *OutExitCode = ExitCode; }
        return ExitCode == 0;
    }

    /** Build absolute path to the lua resolver script. */
    FString GetLuaScriptPath()
    {
        return TEXT("/var/hermes/skills/fallback-pathfinding.lua");
    }

    /** Build absolute path to the cache index. */
    FString GetCacheIndexPath()
    {
        return FString(FPlatformProcess::UserHomeDir()) / TEXT(".hermes/cache/assets.lock");
    }

    /** Get a cache entry file path for a relative asset path. */
    FString GetCacheEntryPath(const FString& RelPath)
    {
        FString Sanitised = RelPath;
        Sanitised.ReplaceInline(TEXT("/"), TEXT("_"));
        Sanitised.ReplaceInline(TEXT("\\"), TEXT("_"));
        return FString(FPlatformProcess::UserHomeDir()) / TEXT(".hermes/cache") / Sanitised;
    }

    /** Check if a file exists and is younger than MaxAgeSeconds. */
    bool IsCacheFileFresh(const FString& Path, int64 MaxAgeSeconds = 86400)
    {
        if (!IFileManager::Get().FileExists(*Path))
        {
            return false;
        }
        const FDateTime ModTime = IFileManager::Get().GetTimeStamp(*Path);
        const FTimespan Age = FDateTime::UtcNow() - ModTime;
        return Age.GetTotalSeconds() < MaxAgeSeconds;
    }
}

// ═══════════════════════════════════════════════════════════════
//  Tier 1: Cache lookup
// ═══════════════════════════════════════════════════════════════

bool UAssetResolver::LookupCache(const FString& RelPath, FString& OutAbsPath)
{
    const FString CacheFile = GetCacheEntryPath(RelPath);

    if (!IsCacheFileFresh(CacheFile))
    {
        return false;
    }

    FString CachedPath;
    if (!FFileHelper::LoadFileToString(CachedPath, *CacheFile))
    {
        return false;
    }

    CachedPath.TrimStartAndEndInline();

    // Verify the cached path still points to a real file.
    if (!IFileManager::Get().FileExists(*CachedPath))
    {
        // Dead cache entry — clean it up.
        IFileManager::Get().Delete(*CacheFile, false, true);
        return false;
    }

    OutAbsPath = CachedPath;
    return true;
}

// ═══════════════════════════════════════════════════════════════
//  Tier 2: Perforce p4 where
// ═══════════════════════════════════════════════════════════════

bool UAssetResolver::QueryPerforce(
    const FString& RelPath,
    FString& OutAbsPath,
    FString& OutError)
{
    const FString DepotPath = MakeDepotPath(RelPath);

    // ── Build p4 where command ──────────────────────────────
    FString Command;
    {
        FString Port   = FPlatformMisc::GetEnvironmentVariable(TEXT("P4PORT"));
        FString User   = FPlatformMisc::GetEnvironmentVariable(TEXT("P4USER"));
        FString Client = FPlatformMisc::GetEnvironmentVariable(TEXT("P4CLIENT"));

        if (Port.IsEmpty())   Port   = TEXT("perforce:1666");
        if (User.IsEmpty())   User   = FPlatformProcess::UserName();
        if (Client.IsEmpty()) Client = FPlatformProcess::ComputerName();

        Command = FString::Printf(
            TEXT("p4 -p %s -u %s -c %s where \"%s\" 2>&1"),
            *Port, *User, *Client, *DepotPath
        );
    }

    FString Output;
    int32 ExitCode = 0;
    const bool bOk = RunCommand(Command, Output, &ExitCode);

    if (!bOk || ExitCode != 0)
    {
        // Detect credential error.
        if (Output.Contains(TEXT("Perforce password")) ||
            Output.Contains(TEXT("login")))
        {
            OutError = TEXT("credential_needed");
            return false;
        }
        OutError = Output.TrimStartAndEnd();
        return false;
    }

    // Parse: //depot/path //client/path /local/path
    TArray<FString> Tokens;
    Output.ParseIntoArrayWS(Tokens, nullptr);

    if (Tokens.Num() >= 3)
    {
        OutAbsPath = Tokens[2];
        // Strip trailing "..."
        OutAbsPath.RemoveFromEnd(TEXT("..."));
        return true;
    }

    OutError = TEXT("parse_failed");
    return false;
}

// ═══════════════════════════════════════════════════════════════
//  Public API
// ═══════════════════════════════════════════════════════════════

FString UAssetResolver::MakeDepotPath(const FString& RelPath)
{
    FString CleanPath = RelPath;
    CleanPath.ReplaceInline(TEXT("\\"), TEXT("/"));
    if (!CleanPath.StartsWith(TEXT("/")))
    {
        CleanPath = TEXT("/") + CleanPath;
    }
    return FString(DepotRoot()) + CleanPath;
}

FAssetResolutionResult UAssetResolver::ResolveAsset(
    const FString& RelPath,
    bool bSync)
{
    FAssetResolutionResult Result;

    if (RelPath.IsEmpty())
    {
        Result.ErrorMessage = TEXT("no_path_provided");
        Result.Tier = EAssetResolutionTier::Failed;
        return Result;
    }

    // ── Tier 1: Cache ───────────────────────────────────────
    FString Resolved;
    if (LookupCache(RelPath, Resolved))
    {
        Result.bFound       = true;
        Result.Tier         = EAssetResolutionTier::Cache;
        Result.ResolvedPath = Resolved;
        return Result;
    }

    // ── Tier 2: Perforce ────────────────────────────────────
    if (QueryPerforce(RelPath, Resolved, Result.ErrorMessage))
    {
        // Cache this resolution for next time.
        const FString CacheFile = GetCacheEntryPath(RelPath);
        FFileHelper::SaveStringToFile(Resolved, *CacheFile);

        // Optionally force-sync.
        if (bSync)
        {
            FString SyncCmd = FString::Printf(
                TEXT("p4 sync -f \"%s\" 2>&1"), *Resolved);
            FString SyncOut;
            RunCommand(SyncCmd, SyncOut);
        }

        Result.bFound       = true;
        Result.Tier         = EAssetResolutionTier::Perforce;
        Result.ResolvedPath = Resolved;
        return Result;
    }

    // ── Tier 3: Credential needed ───────────────────────────
    if (Result.ErrorMessage.Contains(TEXT("credential_needed")))
    {
        Result.bFound       = false;
        Result.Tier         = EAssetResolutionTier::NeedsCredential;
        Result.ActionHint   = TEXT("Run p4 login or call SubmitP4Credential()");
        return Result;
    }

    // ── Unrecoverable ───────────────────────────────────────
    Result.bFound = false;
    Result.Tier   = EAssetResolutionTier::Failed;
    return Result;
}

bool UAssetResolver::SubmitP4Credential(const FString& Password)
{
    // Echo the password to p4 login via stdin.
    // p4 login reads password from stdin, not command line.
    const FString Command = TEXT("p4 login 2>&1");
    const FString StdinData = Password + TEXT("\n");

    void* ReadPipe  = nullptr;
    void* WritePipe = nullptr;
    FPlatformProcess::CreatePipe(ReadPipe, WritePipe);

    FProcHandle Proc = FPlatformProcess::CreateProc(
        nullptr, const_cast<TCHAR*>(*Command),
        false, true, true, nullptr, 0, nullptr, WritePipe, ReadPipe
    );

    if (!Proc.IsValid())
    {
        FPlatformProcess::ClosePipe(ReadPipe, WritePipe);
        return false;
    }

    // Write password to stdin.
    FPlatformProcess::WritePipe(WritePipe, StdinData);
    FPlatformProcess::ClosePipe(WritePipe, nullptr); // close stdin (EOF)

    FString Output;
    while (FPlatformProcess::IsProcRunning(Proc))
    {
        Output += FPlatformProcess::ReadPipe(ReadPipe);
        FPlatformProcess::Sleep(0.01f);
    }
    Output += FPlatformProcess::ReadPipe(ReadPipe);

    int32 ExitCode = 0;
    FPlatformProcess::GetProcReturnCode(Proc, &ExitCode);
    FPlatformProcess::CloseProc(Proc);
    FPlatformProcess::ClosePipe(nullptr, ReadPipe);

    // p4 login exits 0 on success, non-zero on wrong password.
    return ExitCode == 0 && !Output.Contains(TEXT("Password invalid"));
}

UObject* UAssetResolver::LoadAssetWithFallback(
    const FSoftObjectPath& Path,
    EAssetResolutionTier& OutTier)
{
    OutTier = EAssetResolutionTier::Failed;

    // Try direct load first.
    UObject* Obj = Path.TryLoad();
    if (Obj)
    {
        OutTier = EAssetResolutionTier::Direct;
        return Obj;
    }

    // Build relative path from the soft path.
    FString PackageName = Path.GetAssetPath().GetPackageName();
    // Convert /Game/... → Content/...
    FString RelPath = PackageName;
    if (RelPath.StartsWith(TEXT("/Game/")))
    {
        RelPath = TEXT("Content") + RelPath.RightChop(5);
    }
    RelPath += TEXT(".uasset");

    // Run the fallback resolver.
    FAssetResolutionResult Result = ResolveAsset(RelPath, true); // sync on resolve
    OutTier = Result.Tier;

    if (Result.bFound)
    {
        // Now that the asset is on disk, retry the load.
        Obj = Path.TryLoad();
        return Obj;
    }

    return nullptr;
}
