// Copyright DCP. All Rights Reserved.
//
// Unit tests for MagmaFluidActor + MagmaProjectile.
//
// Run with:
//   Session Frontend > Automation > DCP.FX.Magma
//   - or -
//   UE4Editor-Cmd DCP_FX.uproject -ExecCmds="Automation RunTests DCP.FX.Magma" -unattended

#include "Misc/AutomationTest.h"
#include "MagmaFluidActor.h"
#include "MagmaProjectile.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "TimerManager.h"
#include "Tests/AutomationEditorCommon.h"

// ═══════════════════════════════════════════════════════════════
//  Helpers
// ═══════════════════════════════════════════════════════════════

namespace MagmaTestHelpers
{
    /** Spawn a temporary AMagmaFluidActor in the PIE world. */
    AMagmaFluidActor* SpawnFluidActor(UWorld* World)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        return World->SpawnActor<AMagmaFluidActor>(Params);
    }

    /** Spawn a temporary AMagmaProjectile. */
    AMagmaProjectile* SpawnProjectile(UWorld* World)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        return World->SpawnActor<AMagmaProjectile>(Params);
    }
}

// ═══════════════════════════════════════════════════════════════
//  AMagmaFluidActor — No-Tick Constraint
// ═══════════════════════════════════════════════════════════════

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FMagmaFluidActor_TickIsDisabled,
    "DCP.FX.Magma.FluidActor.TickIsDisabled",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMagmaFluidActor_TickIsDisabled::RunTest(const FString& Parameters)
{
    auto* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World)
    {
        AddError(TEXT("Failed to create test world"));
        return false;
    }

    AMagmaFluidActor* Actor = MagmaTestHelpers::SpawnFluidActor(World);
    TestNotNull(TEXT("Actor spawned"), Actor);

    //   Hard constraint: Tick must be disabled.
    TestFalse(TEXT("PrimaryActorTick.bCanEverTick == false"),
              Actor->PrimaryActorTick.bCanEverTick);
    TestFalse(TEXT("PrimaryActorTick.bStartWithTickEnabled == false"),
              Actor->PrimaryActorTick.bStartWithTickEnabled);

    Actor->Destroy();
    return true;
}

// ═══════════════════════════════════════════════════════════════
//  AMagmaFluidActor — Material Setter Clamping
// ═══════════════════════════════════════════════════════════════

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FMagmaFluidActor_SetterClamping,
    "DCP.FX.Magma.FluidActor.SetterClamping",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMagmaFluidActor_SetterClamping::RunTest(const FString& Parameters)
{
    auto* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) { return false; }

    AMagmaFluidActor* Actor = MagmaTestHelpers::SpawnFluidActor(World);

    // ── EmissiveIntensity bounds [1, 50] ────────────────────
    Actor->SetEmissiveIntensity(-999.0f);
    TestEqual(TEXT("EmissiveIntensity clamped low"),  Actor->GetEmissiveIntensity(), 1.0f);
    Actor->SetEmissiveIntensity(9999.0f);
    TestEqual(TEXT("EmissiveIntensity clamped high"), Actor->GetEmissiveIntensity(), 50.0f);
    Actor->SetEmissiveIntensity(12.0f);
    TestEqual(TEXT("EmissiveIntensity in range"),     Actor->GetEmissiveIntensity(), 12.0f);

    // ── CrustThreshold bounds [0, 1] ────────────────────────
    Actor->SetCrustThreshold(-0.5f);
    TestEqual(TEXT("CrustThreshold clamped low"),  Actor->GetCrustThreshold(), 0.0f);
    Actor->SetCrustThreshold(2.0f);
    TestEqual(TEXT("CrustThreshold clamped high"), Actor->GetCrustThreshold(), 1.0f);
    Actor->SetCrustThreshold(0.35f);
    TestEqual(TEXT("CrustThreshold in range"),     Actor->GetCrustThreshold(), 0.35f);

    // ── OpacityDensityScale bounds [0, 1] ───────────────────
    Actor->SetOpacityDensityScale(1.5f);
    TestEqual(TEXT("OpacityDensityScale clamped high"),
              Actor->GetOpacityDensityScale(), 1.0f);

    // ── TemperatureMultiplier bounds [0.5, 5] ───────────────
    Actor->SetTemperatureMultiplier(0.1f);
    TestEqual(TEXT("TemperatureMultiplier clamped low"),
              Actor->GetTemperatureMultiplier(), 0.5f);

    Actor->Destroy();
    return true;
}

// ═══════════════════════════════════════════════════════════════
//  AMagmaFluidActor — Lazy Push (no Niagara component → no crash)
// ═══════════════════════════════════════════════════════════════

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FMagmaFluidActor_LazyPushNoCrash,
    "DCP.FX.Magma.FluidActor.LazyPushNoCrash",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMagmaFluidActor_LazyPushNoCrash::RunTest(const FString& Parameters)
{
    auto* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) { return false; }

    AMagmaFluidActor* Actor = MagmaTestHelpers::SpawnFluidActor(World);

    // No FluidSystem assigned → FluidComponent stays null.
    // Setters must NOT crash when there is no Niagara component.
    AddExpectedMessage(TEXT("Setters survived nullptr FluidComponent"));

    Actor->SetEmissiveIntensity(30.0f);
    Actor->SetTemperatureMultiplier(2.0f);
    Actor->SetOpacityDensityScale(0.5f);
    Actor->SetCrustThreshold(0.1f);

    // If we get here without a crash, test passes.
    TestTrue(TEXT("Setters handle null FluidComponent gracefully"), true);

    Actor->Destroy();
    return true;
}

// ═══════════════════════════════════════════════════════════════
//  AMagmaFluidActor — Network Culling Distance
// ═══════════════════════════════════════════════════════════════

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FMagmaFluidActor_NetworkCullingDistance,
    "DCP.FX.Magma.FluidActor.NetworkCullingDistance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMagmaFluidActor_NetworkCullingDistance::RunTest(const FString& Parameters)
{
    auto* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) { return false; }

    AMagmaFluidActor* Actor = MagmaTestHelpers::SpawnFluidActor(World);
    Actor->NetCullDistance = 1500.0f;
    Actor->BeginPlay();  // triggers SetNetCullDistanceSquared

    const float CullDist = Actor->GetNetCullDistance();
    TestTrue(TEXT("NetCullDistance > 0"), CullDist > 0.0f);

    // LOD0 budget: VolumeResolution must be ≤ 256 (hard cap for ~150K tri).
    TestTrue(TEXT("VolumeResolution in LOD0 budget"),
             Actor->VolumeResolution >= 64 && Actor->VolumeResolution <= 256);

    Actor->Destroy();
    return true;
}

// ═══════════════════════════════════════════════════════════════
//  AMagmaProjectile — Substep Physics Parameters
// ═══════════════════════════════════════════════════════════════

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FMagmaProjectile_SubstepPhysicsParams,
    "DCP.FX.Magma.Projectile.SubstepPhysicsParams",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMagmaProjectile_SubstepPhysicsParams::RunTest(const FString& Parameters)
{
    auto* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) { return false; }

    AMagmaProjectile* Proj = MagmaTestHelpers::SpawnProjectile(World);
    TestNotNull(TEXT("Projectile spawned"), Proj);
    TestNotNull(TEXT("ProjectileMovement component exists"), Proj->ProjectileMovement);

    //   Substep physics must be enabled.
    TestEqual(TEXT("MaxSimulationTimeStep = 1/120"),
              Proj->ProjectileMovement->MaxSimulationTimeStep, 1.0f / 120.0f);
    TestEqual(TEXT("MaxSimulationIterations = 8"),
              Proj->ProjectileMovement->MaxSimulationIterations, 8);

    //   No interpolation fallback — physics sub-steps only.
    TestFalse(TEXT("bInterpMovement == false"),
              Proj->ProjectileMovement->bInterpMovement);
    TestFalse(TEXT("bInterpRotation == false"),
              Proj->ProjectileMovement->bInterpRotation);

    //   CCD sweep enabled (no tunneling).
    TestTrue(TEXT("bSweepCollision == true"),
             Proj->ProjectileMovement->bSweepCollision);

    //   Gravity scale must be non-zero (projectile actually falls).
    TestTrue(TEXT("ProjectileGravityScale > 0"),
             Proj->ProjectileMovement->ProjectileGravityScale > 0.0f);

    Proj->Destroy();
    return true;
}

// ═══════════════════════════════════════════════════════════════
//  AMagmaProjectile — LaunchFromMagma sets velocity
// ═══════════════════════════════════════════════════════════════

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FMagmaProjectile_LaunchSetsVelocity,
    "DCP.FX.Magma.Projectile.LaunchSetsVelocity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMagmaProjectile_LaunchSetsVelocity::RunTest(const FString& Parameters)
{
    auto* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) { return false; }

    AMagmaProjectile* Proj = MagmaTestHelpers::SpawnProjectile(World);

    const FVector PoolOrigin(0.0f, 0.0f, 0.0f);
    const float   PoolRadius = 150.0f;

    Proj->LaunchFromMagma(PoolOrigin, PoolRadius);

    // Velocity must be non-zero after launch.
    const float Speed = Proj->ProjectileMovement->Velocity.Size();
    TestTrue(TEXT("Velocity > 0 after launch"), Speed > 0.0f);

    // Velocity must fall within the configured range.
    TestTrue(TEXT("Speed within InitialSpeedRange"),
             Speed >= Proj->InitialSpeedRange.X && Speed <= Proj->InitialSpeedRange.Y * 1.5f);
    //   *1.5f upper tolerance because the Z component adds to magnitude.

    // Projectile must be active.
    TestTrue(TEXT("ProjectileMovement is active"),
             Proj->ProjectileMovement->IsActive());

    Proj->Destroy();
    return true;
}

// ═══════════════════════════════════════════════════════════════
//  AMagmaProjectile — No Tick
// ═══════════════════════════════════════════════════════════════

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FMagmaProjectile_NoTick,
    "DCP.FX.Magma.Projectile.NoTick",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMagmaProjectile_NoTick::RunTest(const FString& Parameters)
{
    auto* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) { return false; }

    AMagmaProjectile* Proj = MagmaTestHelpers::SpawnProjectile(World);

    //   Hard constraint: Tick must be disabled.
    TestFalse(TEXT("MagmaProjectile Tick disabled"), Proj->PrimaryActorTick.bCanEverTick);

    Proj->Destroy();
    return true;
}

// ═══════════════════════════════════════════════════════════════
//  AMagmaFluidActor — Projectile Pool Cap Enforcement
// ═══════════════════════════════════════════════════════════════

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FMagmaFluidActor_ProjectilePoolCap,
    "DCP.FX.Magma.FluidActor.ProjectilePoolCap",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FMagmaFluidActor_ProjectilePoolCap::RunTest(const FString& Parameters)
{
    auto* World = FAutomationEditorCommonUtils::CreateNewMap();
    if (!World) { return false; }

    AMagmaFluidActor* Actor = MagmaTestHelpers::SpawnFluidActor(World);

    //   Cap must be a positive finite number.
    TestTrue(TEXT("MaxProjectilesAlive is positive"),
             Actor->MaxProjectilesAlive > 0);
    TestTrue(TEXT("MaxProjectilesAlive is reasonable"),
             Actor->MaxProjectilesAlive <= 64);

    //   Interval must be > 0 (otherwise we'd spam every timer tick).
    TestTrue(TEXT("ProjectileInterval > 0"),
             Actor->ProjectileInterval > 0.0f);

    Actor->Destroy();
    return true;
}
