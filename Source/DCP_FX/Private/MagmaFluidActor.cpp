// Copyright DCP. All Rights Reserved.

#include "MagmaFluidActor.h"
#include "MagmaProjectile.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraFunctionLibrary.h"
#include "Engine/World.h"
#include "TimerManager.h"

// ═══════════════════════════════════════════════════════════════
//  Construction
// ═══════════════════════════════════════════════════════════════

AMagmaFluidActor::AMagmaFluidActor()
{
    // No Tick — every continuous behaviour lives in Niagara.
    PrimaryActorTick.bCanEverTick = false;
    PrimaryActorTick.bStartWithTickEnabled = false;

    // Reasonable defaults (also reflected in header initialisers).
    SourceOrigin          = FVector::ZeroVector;
    SourceRadius          = 120.0f;
    VolumeResolution      = 196;
    NetCullDistance       = 1500.0f;
    ProjectileInterval    = 2.5f;
    MaxProjectilesAlive   = 12;
    EmissiveIntensity     = 12.0f;
    TemperatureMultiplier = 1.3f;
    OpacityDensityScale   = 0.8f;
    CrustThreshold        = 0.25f;

    // Root component so the actor has a valid transform.
    USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Root->SetMobility(EComponentMobility::Static);
    SetRootComponent(Root);
}

// ═══════════════════════════════════════════════════════════════
//  Lifecycle
// ═══════════════════════════════════════════════════════════════

void AMagmaFluidActor::BeginPlay()
{
    Super::BeginPlay();

    // ── Network culling ─────────────────────────────────────
    SetNetCullDistanceSquared(NetCullDistance * NetCullDistance);

    // ── Spawn & configure Niagara components ────────────────
    SpawnAndConfigureComponents();

    // ── Start projectile ejection timer (runs on this actor,
    //    not a Tick — fired by the engine timer manager) ─────
    if (ProjectileClass && ProjectileInterval > 0.0f)
    {
        GetWorldTimerManager().SetTimer(
            ProjectileTimerHandle,
            this,
            &AMagmaFluidActor::SpawnProjectile,
            ProjectileInterval,
            true,   // loop
            0.0f    // first delay = 0 → fire immediately
        );
    }
}

void AMagmaFluidActor::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(ProjectileTimerHandle);
    Super::EndPlay(Reason);
}

// ═══════════════════════════════════════════════════════════════
//  Component wiring  (run once at BeginPlay — cold afterwards)
// ═══════════════════════════════════════════════════════════════

void AMagmaFluidActor::SpawnAndConfigureComponents()
{
    // ── Fluid system ────────────────────────────────────────
    if (FluidSystem)
    {
        FluidComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
            GetWorld(),
            FluidSystem,
            GetActorLocation(),
            GetActorRotation(),
            FVector::OneVector,
            true,                 // auto-destroy
            true,                 // auto-activate
            ENCPoolMethod::None
        );

        if (FluidComponent.IsValid())
        {
            // Push set-once source parameters.
            FluidComponent->SetVariableVec3(FName("SourceOrigin"),  SourceOrigin);
            FluidComponent->SetVariableFloat(FName("SourceRadius"), SourceRadius);

            // Push volume resolution for LOD proxy mesh.
            FluidComponent->SetVariableInt(FName("VolumeResolution"), VolumeResolution);

            // Push initial material values (lazy-push on change handled by setters).
            FluidComponent->SetVariableFloat(FName("EmissiveIntensity"),      EmissiveIntensity);
            FluidComponent->SetVariableFloat(FName("TemperatureMultiplier"),  TemperatureMultiplier);
            FluidComponent->SetVariableFloat(FName("OpacityDensityScale"),    OpacityDensityScale);
            FluidComponent->SetVariableFloat(FName("CrustThreshold"),         CrustThreshold);
        }
    }

    // ── Ember system ────────────────────────────────────────
    if (EmberSystem)
    {
        EmberComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
            GetWorld(),
            EmberSystem,
            GetActorLocation(),
            GetActorRotation(),
            FVector::OneVector,
            true,
            true,
            ENCPoolMethod::None
        );

        if (EmberComponent.IsValid())
        {
            EmberComponent->SetVariableVec3(FName("SourceOrigin"),  SourceOrigin);
            EmberComponent->SetVariableFloat(FName("SourceRadius"), SourceRadius);
        }
    }
}

// ═══════════════════════════════════════════════════════════════
//  Material parameter setters  (lazy-push: only on value change)
// ═══════════════════════════════════════════════════════════════

void AMagmaFluidActor::PushMaterialParam(FName ParamName, float Value) const
{
    if (FluidComponent.IsValid())
    {
        FluidComponent->SetVariableFloat(ParamName, Value);
    }
}

void AMagmaFluidActor::SetEmissiveIntensity(float Value)
{
    const float Clamped = FMath::Clamp(Value, 1.0f, 50.0f);
    if (!FMath::IsNearlyEqual(EmissiveIntensity, Clamped))
    {
        EmissiveIntensity = Clamped;
        PushMaterialParam(FName("EmissiveIntensity"), EmissiveIntensity);
    }
}

void AMagmaFluidActor::SetTemperatureMultiplier(float Value)
{
    const float Clamped = FMath::Clamp(Value, 0.5f, 5.0f);
    if (!FMath::IsNearlyEqual(TemperatureMultiplier, Clamped))
    {
        TemperatureMultiplier = Clamped;
        PushMaterialParam(FName("TemperatureMultiplier"), TemperatureMultiplier);
    }
}

void AMagmaFluidActor::SetOpacityDensityScale(float Value)
{
    const float Clamped = FMath::Clamp(Value, 0.0f, 1.0f);
    if (!FMath::IsNearlyEqual(OpacityDensityScale, Clamped))
    {
        OpacityDensityScale = Clamped;
        PushMaterialParam(FName("OpacityDensityScale"), OpacityDensityScale);
    }
}

void AMagmaFluidActor::SetCrustThreshold(float Value)
{
    const float Clamped = FMath::Clamp(Value, 0.0f, 1.0f);
    if (!FMath::IsNearlyEqual(CrustThreshold, Clamped))
    {
        CrustThreshold = Clamped;
        PushMaterialParam(FName("CrustThreshold"), CrustThreshold);
    }
}

// ═══════════════════════════════════════════════════════════════
//  Projectile ejection  (timer-driven, not Tick)
// ═══════════════════════════════════════════════════════════════

void AMagmaFluidActor::SpawnProjectile()
{
    if (!ProjectileClass || !GetWorld())
    {
        return;
    }

    // Prune dead entries so the count stays honest.
    PruneDeadProjectiles();

    // Respect the pool cap.
    if (ActiveProjectiles.Num() >= MaxProjectilesAlive)
    {
        return;
    }

    // ── Compute spawn location on the magma surface ─────────
    const float Angle  = FMath::RandRange(0.0f, TWOPI);
    const float Radius = FMath::RandRange(SourceRadius * 0.3f, SourceRadius * 0.8f);
    const FVector SpawnPos = SourceOrigin + FVector(
        FMath::Cos(Angle) * Radius,
        FMath::RandRange(20.0f, 60.0f),  // above the surface
        FMath::Sin(Angle) * Radius
    );

    // ── Spawn parameters ───────────────────────────────────
    FActorSpawnParameters SpawnParams;
    SpawnParams.Owner                          = this;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

    AMagmaProjectile* Projectile = GetWorld()->SpawnActor<AMagmaProjectile>(
        ProjectileClass, SpawnPos, FRotator::ZeroRotator, SpawnParams);

    if (Projectile)
    {
        Projectile->LaunchFromMagma(SourceOrigin, SourceRadius);
        ActiveProjectiles.Add(Projectile);
    }
}

void AMagmaFluidActor::PruneDeadProjectiles()
{
    ActiveProjectiles.RemoveAll([](const TWeakObjectPtr<AMagmaProjectile>& Ptr)
    {
        return !Ptr.IsValid() || Ptr->IsPendingKill();
    });
}
