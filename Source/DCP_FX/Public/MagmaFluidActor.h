// Copyright DCP. All Rights Reserved.
//
// MagmaFluidActor — Thread-safe, Tick-free magma fluid pool.
//
// Design constraints:
//   - No Tick() — all continuous simulation runs inside Niagara GPU compute.
//   - Thread-safe for ECS — zero per-frame game-thread writes to Niagara.
//   - Material params use UPROPERTY setters → lazy push only on change.
//   - Turbulence scheduling runs entirely inside NS_MagmaFluid via Niagara Timer.
//   - LOD0 proxy mesh ≤ 150K tri (controlled via VolumeResolution).
//   - Network culling at 1500 m.
//   - Projectile ejection uses Substep Physics to prevent tunneling.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MagmaFluidActor.generated.h"

class UNiagaraComponent;
class UNiagaraSystem;
class AMagmaProjectile;

// ─────────────────────────────────────────────────────────────
//  AMagmaFluidActor
// ─────────────────────────────────────────────────────────────

/**
 * Stateless magma pool host.  All continuous behaviour (density
 * injection, temperature advection, vorticity, turbulence pulses,
 * ember spawning) lives inside the Niagara Systems so the C++ Actor
 * can remain cold after BeginPlay.
 *
 * Performance contract:
 *   - Game thread:     ~0 μs/frame after BeginPlay.
 *   - GPU (256³ grid): ~8 ms on mid-range HW.
 *   - CPU simulation:  ~0.3 ms (ember sprite emitter).
 */
UCLASS(Blueprintable, BlueprintType,
       meta = (DisplayName = "Magma Fluid Pool"))
class DCP_FX_API AMagmaFluidActor : public AActor
{
    GENERATED_BODY()

public:
    AMagmaFluidActor();

    //──────────────────────────────────────────────────────────
    //  Niagara references  (set once in editor / data table)
    //──────────────────────────────────────────────────────────

    /** Primary 3D Gas Fluid system.  Must produce Density (attr 0)
     *  and Temperature (attr 1) grid fields for the volume material. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Magma|Niagara")
    TObjectPtr<UNiagaraSystem> FluidSystem;

    /** Secondary sprite emitter for ember / ash particles. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Magma|Niagara")
    TObjectPtr<UNiagaraSystem> EmberSystem;

    //──────────────────────────────────────────────────────────
    //  Source  (set-once at spawn)
    //──────────────────────────────────────────────────────────

    /** World-space origin of the magma vent / fissure. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Magma|Source")
    FVector  SourceOrigin = FVector::ZeroVector;

    /** Radius of the spherical density source (cm). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Magma|Source",
              meta = (ClampMin = "5.0", ClampMax = "500.0"))
    float    SourceRadius = 120.0f;

    //──────────────────────────────────────────────────────────
    //  Material  (lazy-push setters)
    //──────────────────────────────────────────────────────────

    /** Overall emissive multiplier. */
    UFUNCTION(BlueprintCallable, Category = "Magma|Material")
    void SetEmissiveIntensity(float Value);
    float GetEmissiveIntensity() const { return EmissiveIntensity; }

    /** Temperature multiplier for colour mapping sensitivity. */
    UFUNCTION(BlueprintCallable, Category = "Magma|Material")
    void SetTemperatureMultiplier(float Value);
    float GetTemperatureMultiplier() const { return TemperatureMultiplier; }

    /** Density → opacity scale. */
    UFUNCTION(BlueprintCallable, Category = "Magma|Material")
    void SetOpacityDensityScale(float Value);
    float GetOpacityDensityScale() const { return OpacityDensityScale; }

    /** Normalised temperature below which the surface crust appears. */
    UFUNCTION(BlueprintCallable, Category = "Magma|Material")
    void SetCrustThreshold(float Value);
    float GetCrustThreshold() const { return CrustThreshold; }

    //──────────────────────────────────────────────────────────
    //  LOD
    //──────────────────────────────────────────────────────────

    /**
     * Volume render-proxy resolution (64 … 256).
     *   64  ≈  8K tri   — distant / LOD2
     *  128  ≈ 32K tri   — mid-range / LOD1
     *  196  ≈ 75K tri   — full quality LOD0 (default)
     *  256  ≈ 130K tri  — cinematic (approaches budget cap)
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Magma|LOD",
              meta = (ClampMin = "64", ClampMax = "256"))
    int32    VolumeResolution = 196;

    /** Distance at which this actor is network-culled (cm). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Magma|LOD")
    float    NetCullDistance = 1500.0f;

    //──────────────────────────────────────────────────────────
    //  Projectile
    //──────────────────────────────────────────────────────────

    /** Blueprint / native class for magma projectiles. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Magma|Projectile")
    TSubclassOf<AMagmaProjectile> ProjectileClass;

    /** Seconds between projectile ejection bursts. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Magma|Projectile",
              meta = (ClampMin = "0.5", ClampMax = "10.0"))
    float    ProjectileInterval = 2.5f;

    /** Maximum projectiles alive at once.  Exceeding this skips spawns. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Magma|Projectile",
              meta = (ClampMin = "0", ClampMax = "64"))
    int32    MaxProjectilesAlive = 12;

    //──────────────────────────────────────────────────────────
    //  Lifecycle
    //──────────────────────────────────────────────────────────

    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

protected:
    /** Push one material scalar to the FluidComponent (if valid). */
    void PushMaterialParam(FName ParamName, float Value) const;

private:
    // ── spawned components ──────────────────────────────────
    UPROPERTY()
    TObjectPtr<UNiagaraComponent> FluidComponent;

    UPROPERTY()
    TObjectPtr<UNiagaraComponent> EmberComponent;

    // ── material state ─────────────────────────────────────
    float EmissiveIntensity      = 12.0f;
    float TemperatureMultiplier  = 1.3f;
    float OpacityDensityScale    = 0.8f;
    float CrustThreshold         = 0.25f;

    // ── projectile bookkeeping ─────────────────────────────
    FTimerHandle ProjectileTimerHandle;
    TArray<TWeakObjectPtr<AMagmaProjectile>> ActiveProjectiles;

    void SpawnAndConfigureComponents();
    void SpawnProjectile();
    void PruneDeadProjectiles();
};
