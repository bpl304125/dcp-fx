// Copyright DCP. All Rights Reserved.
//
// MagmaProjectile — Substep-physics lava blob ejected from the magma pool.
//
// Uses UProjectileMovementComponent with MaxSimulationTimeStep = 1/120s
// (8 iterations max) so fast-moving projectiles never tunnel through
// thin collision geometry.  No Tick() — life-cycle is fully automatic.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MagmaProjectile.generated.h"

class UProjectileMovementComponent;
class UStaticMeshComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class USphereComponent;

UCLASS(Blueprintable, BlueprintType,
       meta = (DisplayName = "Magma Projectile"))
class DCP_FX_API AMagmaProjectile : public AActor
{
    GENERATED_BODY()

public:
    AMagmaProjectile();

    //──────────────────────────────────────────────────────────
    //  Components
    //──────────────────────────────────────────────────────────

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<UStaticMeshComponent> Mesh;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

    /** Optional Niagara trail (spawned at runtime, auto-destroyed). */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<UNiagaraComponent> Trail;

    //──────────────────────────────────────────────────────────
    //  Assets  (set in BP or data table)
    //──────────────────────────────────────────────────────────

    /** Niagara system to attach as a trail (e.g. fire + smoke ribbon). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|VFX")
    TObjectPtr<UNiagaraSystem> TrailSystem;

    /** Mesh for the blob itself (spherical, ~20 cm radius). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Mesh")
    TObjectPtr<UStaticMesh> BlobMesh;

    //──────────────────────────────────────────────────────────
    //  Substep Physics  (tuned for 800–2000 u/s projectiles)
    //──────────────────────────────────────────────────────────

    /**
     * Physics sub-step duration (seconds).
     * 1/120 = 8.3 ms → no single step exceeds 8.3 ms of flight time.
     * With MaxSimulationIterations = 8 this handles frame spikes up to
     * 66 ms without visual popping.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Physics",
              meta = (ClampMin = "0.001", ClampMax = "0.05"))
    float MaxSimulationTimeStep = 1.0f / 120.0f;

    /** Maximum sub-steps per frame.  At 60 fps with 1/120s step this
     *  gives a 4× safety margin before physics fidelity degrades. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Physics",
              meta = (ClampMin = "1", ClampMax = "32"))
    int32 MaxSimulationIterations = 8;

    /** Initial speed range (u/s). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Physics")
    FVector2D InitialSpeedRange = FVector2D(400.0f, 1200.0f);

    /** Gravity scale (0.6 = slightly denser than water). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Physics",
              meta = (ClampMin = "0.0", ClampMax = "2.0"))
    float ProjectileGravityScale = 0.6f;

    /** Seconds until the projectile auto-destroys. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Physics",
              meta = (ClampMin = "0.5", ClampMax = "20.0"))
    float LifeSpanSeconds = 4.0f;

    //──────────────────────────────────────────────────────────
    //  Launch
    //──────────────────────────────────────────────────────────

    /**
     * Fire the projectile from the magma pool surface.
     * @param PoolOrigin  World-space centre of the magma pool.
     * @param PoolRadius  Radius of the pool (used for lateral scatter).
     */
    UFUNCTION(BlueprintCallable, Category = "Projectile")
    void LaunchFromMagma(const FVector& PoolOrigin, float PoolRadius);

    virtual void BeginPlay() override;
};
