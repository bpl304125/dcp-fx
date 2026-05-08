// Copyright DCP. All Rights Reserved.

#include "MagmaProjectile.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraFunctionLibrary.h"
#include "Engine/World.h"

// ═══════════════════════════════════════════════════════════════
//  Construction
// ═══════════════════════════════════════════════════════════════

AMagmaProjectile::AMagmaProjectile()
{
    // No Tick.
    PrimaryActorTick.bCanEverTick = false;

    // ── Mesh ────────────────────────────────────────────────
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    RootComponent = Mesh;
    Mesh->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
    Mesh->SetSimulatePhysics(false);                // MovementComponent handles physics
    Mesh->SetEnableGravity(false);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->CanCharacterStepUpOn = ECB_No;

    // ── Projectile Movement ────────────────────────────────
    ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
    ProjectileMovement->bAutoActivate               = false;
    ProjectileMovement->bRotationFollowsVelocity     = true;
    ProjectileMovement->RotationRate                 = FRotator::ZeroRotator;

    //   Substep Physics — the core constraint requirement
    ProjectileMovement->bInterpMovement              = false;   // no interpolation — use physics sub-steps
    ProjectileMovement->bInterpRotation              = false;
    ProjectileMovement->MaxSimulationTimeStep        = 1.0f / 120.0f;
    ProjectileMovement->MaxSimulationIterations      = 8;
    ProjectileMovement->bSweepCollision              = true;    // CCD sweep against thin geo

    ProjectileMovement->InitialSpeed                 = 800.0f;
    ProjectileMovement->MaxSpeed                     = 2000.0f;
    ProjectileMovement->ProjectileGravityScale       = 0.6f;
    ProjectileMovement->Bounciness                   = 0.15f;   // lava blob — low bounce
    ProjectileMovement->Friction                     = 0.3f;
    ProjectileMovement->bShouldBounce                = true;
    ProjectileMovement->BounceVelocityStopSimulatingThreshold = 50.0f;

    // ── Trail component (created in BeginPlay) ─────────────

    // ── Life span ──────────────────────────────────────────
    InitialLifeSpan = 4.0f;
}

// ═══════════════════════════════════════════════════════════════
//  Lifecycle
// ═══════════════════════════════════════════════════════════════

void AMagmaProjectile::BeginPlay()
{
    Super::BeginPlay();

    // Apply overridable values from the instance (set in constructor
    // but can be changed on the BP / placed instance).
    ProjectileMovement->MaxSimulationTimeStep   = MaxSimulationTimeStep;
    ProjectileMovement->MaxSimulationIterations = MaxSimulationIterations;
    ProjectileMovement->ProjectileGravityScale  = ProjectileGravityScale;

    InitialLifeSpan = LifeSpanSeconds;

    // ── Spawn trail VFX ────────────────────────────────────
    if (TrailSystem)
    {
        Trail = UNiagaraFunctionLibrary::SpawnSystemAttached(
            TrailSystem,
            RootComponent,
            NAME_None,
            FVector::ZeroVector,
            FRotator::ZeroRotator,
            EAttachLocation::KeepRelativeOffset,
            true    // auto-destroy with owner
        );
    }
}

// ═══════════════════════════════════════════════════════════════
//  Launch
// ═══════════════════════════════════════════════════════════════

void AMagmaProjectile::LaunchFromMagma(const FVector& PoolOrigin, float PoolRadius)
{
    if (!ProjectileMovement)
    {
        return;
    }

    // ── Random velocity vector, biased upward ───────────────
    const float Speed = FMath::RandRange(InitialSpeedRange.X, InitialSpeedRange.Y);

    const float Azimuth  = FMath::RandRange(0.0f, TWOPI);
    const float Elevation = FMath::DegreesToRadians(FMath::RandRange(30.0f, 75.0f)); // launch angle

    const FVector Direction(
        FMath::Cos(Elevation) * FMath::Cos(Azimuth),
        FMath::Sin(Elevation),                              // up
        FMath::Cos(Elevation) * FMath::Sin(Azimuth)
    );

    const FVector Velocity = Direction * Speed;

    ProjectileMovement->Velocity = Velocity;
    ProjectileMovement->SetActive(true);

    // Apply a random initial spin for visual variety.
    Mesh->SetPhysicsAngularVelocityInDegrees(FVector(
        FMath::RandRange(-360.0f, 360.0f),
        FMath::RandRange(-360.0f, 360.0f),
        FMath::RandRange(-360.0f, 360.0f)
    ));
}
