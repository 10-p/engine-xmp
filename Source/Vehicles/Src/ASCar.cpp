/*=============================================================================
	ASCar.cpp: SCar, the Community Edition's car on SVehicle wheels: engine,
	gearbox and brakes turned into the wheels' forces, and the car's state
	packed by the server for its clients (CE 7710's Vehicles.dll).
=============================================================================*/

#include "Vehicles.h"

/*-----------------------------------------------------------------------------
	ASCar.
-----------------------------------------------------------------------------*/

// The car's model, each Karma step: steering towards the driver's input, the engine's torque through the gearbox
// shared among the wheels, the wheels' new spin, and the grip and slip each wheel gives the Karma vehicle model.
// (CE Vehicles.dll 0x10001860)
void ASCar::UpdateVehicle(FLOAT DeltaTime)
{
	guard(ASCar::UpdateVehicle);

	// Steering: towards the wheel angle the input asks for, at no more than SteerSpeed.
	FLOAT MaxSteer = DeltaTime * SteerSpeed;
	FLOAT DeltaSteer = -(MaxSteerAngle * Steering) - ActualSteering;
	DeltaSteer = Clamp<FLOAT>(DeltaSteer, -MaxSteer, MaxSteer);
	ActualSteering += DeltaSteer;

	// Engine: the throttle's share of the torque curve at the current speed, less the engine braking.
	FLOAT EngineTorque = TorqueCurve.Eval(EngineRPM) * OutputGas;
	FLOAT EngineBraking = (1.0f - OutputGas) * (EngineRPM * EngineBrakeFactor * EngineRPM * EngineBrakeRPMScale * EngineBrakeRPMScale);
	EngineTorque -= EngineBraking;

	// The whole gear ratio between the engine and the wheels.
	FLOAT EngineWheelRatio = GearRatios[Gear] * TransRatio;

	// The engine's speed is summed again from the wheels' spin.
	FLOAT NewTotalSpinVel = 0.0f;
	EngineRPM = 0.0f;

	for( INT i=0; i<Wheels.Num(); i++ )
	{
		USVehicleWheel* vw = Wheels(i);

		// Drive: the wheels that spin slower get more of the torque (LSDFactor of it), the rest is shared evenly.
		FLOAT EvenSplit = 1.0f / NumPoweredWheels;
		FLOAT LSDSplit;
		if( TotalSpinVel > 0.1f )
			LSDSplit = (TotalSpinVel - vw->SpinVel) / ((NumPoweredWheels - 1.0f) * TotalSpinVel);
		else
			LSDSplit = EvenSplit;
		FLOAT UseSplit = (1.0f - LSDFactor) * EvenSplit + LSDFactor * LSDSplit;
		FLOAT InvWheelRatio = 1.0f / EngineWheelRatio;
		FLOAT DriveTorque = InvWheelRatio * EngineTorque * UseSplit;

		// Grip: the tyre's longitudinal force against the road times the wheel's radius, against the slip.
		FLOAT GripTorque = WheelLongFrictionScale * FTScale * vw->LongFrictionFunc.Eval( Abs(vw->SlipVel) ) * vw->TireLoad * vw->WheelRadius;
		if( vw->SlipVel < 0.0f )
			GripTorque *= -1.0f;

		// The inertia the wheel turns: the engine's through the gearbox, and its own.
		FLOAT TransInertia = EngineInertia / Abs(GearRatios[Gear] * TransRatio) + vw->WheelInertia;

		// Brakes work against the spin, never more than it takes to stop the wheel this step.
		FLOAT BrakeTorque = MaxBrakeTorque * OutputBrake;
		if( vw->SpinVel > 0.0f )
			BrakeTorque = -BrakeTorque;
		FLOAT LimitBrakeTorque = Abs(vw->SpinVel) * TransInertia / DeltaTime;
		BrakeTorque = Clamp<FLOAT>(BrakeTorque, -LimitBrakeTorque, LimitBrakeTorque);

		FLOAT AppliedTorque = DriveTorque + BrakeTorque;
		FLOAT WheelTorque = AppliedTorque - GripTorque;

		// The force on the car at the road. Torque with the spin drives the wheel; against it, it is friction.
		FLOAT VehicleForce = GripTorque / (FTScale * vw->WheelRadius);
		if( AppliedTorque * vw->SpinVel > 0.0f )
		{
			vw->DriveForce = VehicleForce;
			vw->LongFriction = 0.0f;
		}
		else
		{
			vw->DriveForce = 0.0f;
			vw->LongFriction = Abs(VehicleForce) + MinBrakeFriction * OutputBrake;
		}

		// What the wheel turns back on the chassis.
		vw->ChassisTorque = AppliedTorque * ChassisTorqueScale * -1.0f;

		// The wheel's new spin, never against the gear it is in.
		vw->SpinVel += WheelTorque / TransInertia * DeltaTime;
		if( Gear == 0 && vw->SpinVel > 0.0f )
			vw->SpinVel = 0.0f;
		else if( Gear > 0 && vw->SpinVel < 0.0f )
			vw->SpinVel = 0.0f;

		NewTotalSpinVel += vw->SpinVel;
		EngineRPM += InvWheelRatio * vw->SpinVel;

		// Sideways grip. (The slip curve is read at the wheel's spin.)
		vw->LatFriction = WheelLatFrictionScale * vw->TireLoad;
		vw->LatSlip = vw->LatSlipFunc.Eval(vw->SpinVel);

		// With the handbrake on, the handbrake wheels and the inside rear wheel of a turn (the third wheel turning
		// one way, the fourth the other) slide; the others hold twice as hard.
		if( OutputHandbrake && vw->bHandbrakeWheel )
		{
			vw->LatFriction = vw->HandbrakeFrictionFactor * vw->LatFriction;
			vw->LongFriction *= vw->HandbrakeFrictionFactor;
			vw->LatSlip *= vw->HandbrakeSlipFactor;
		}
		else if( OutputHandbrake )
		{
			if( (i == 2 && ActualSteering < 0.0f) || (i == 3 && ActualSteering > 0.0f) )
			{
				vw->LatFriction = vw->HandbrakeFrictionFactor * vw->LatFriction;
				vw->LongFriction *= vw->HandbrakeFrictionFactor;
				vw->LatSlip *= vw->HandbrakeSlipFactor;
			}
			else
			{
				vw->LongFriction *= 2.0f;
				vw->LatFriction *= 2.0f;
			}
		}

		// Steering goes to the wheels that steer.
		if( vw->SteerType == VST_Steered )
			vw->Steer = ActualSteering;
		else if( vw->SteerType == VST_Inverted )
			vw->Steer = -ActualSteering;
		else
			vw->Steer = 0.0f;
	}

	// Radians per second to revolutions per minute, averaged over the powered wheels, never below 0.01.
	EngineRPM = EngineRPM / NumPoweredWheels * (60.0f / (2.0f * (FLOAT)PI));
	EngineRPM = Max<FLOAT>(EngineRPM, 0.01f);

	TotalSpinVel = NewTotalSpinVel;

	unguard;
}

// After the actor's tick: the car's forward speed, its speed in miles per hour, whether it is upside down and the
// engine's sound pitch; on the server the driver's input is processed and packed for the clients; a steering bone
// is turned with the front wheels. (CE Vehicles.dll 0x10001e50)
UBOOL ASCar::Tick(FLOAT DeltaTime, enum ELevelTick TickType)
{
	guard(ASCar::Tick);

	UBOOL TickDid = Super::Tick(DeltaTime, TickType);
	if( TickDid == 0 )
		return 0;

	FMatrix carTM = LocalToWorld();
	FVector worldForward(carTM.M[0][0], carTM.M[0][1], carTM.M[0][2]);
	FVector worldUp(carTM.M[2][0], carTM.M[2][1], carTM.M[2][2]);

	ForwardVel = Velocity | worldForward;
	CarMPH = Abs( ForwardVel * 3600.0f * (1.0f / 140800.0f) );	// units per second to miles per hour
	bIsInverted = worldUp.Z < 0.2f;

	FLOAT EnginePitch = 128.0 * ((EngineRPM + IdleRPM) / EngineRPMSoundRange);
	EnginePitch = Clamp<FLOAT>(EnginePitch, 0.0f, 255.0f);
	SoundPitch = (BYTE)EnginePitch;

	// The server works out the brakes, gas and gear and packs them for the clients.
	if( Role == ROLE_Authority )
	{
		ProcessCarInput();
		PackState();
	}

	// A steering bone turns about its axis with the wheels.
	if( SteerBoneName != NAME_None )
	{
		check(Mesh);
		USkeletalMesh* smesh = Cast<USkeletalMesh>(Mesh);
		check(smesh);
		USkeletalMeshInstance* inst = (USkeletalMeshInstance*)smesh->MeshGetInstance(this);
		check(inst);

		FLOAT SteerBoneAngle = (ActualSteering / MaxSteerAngle) * SteerBoneMaxAngle * (65535.0f / 360.0f);
		FRotator SteerRot;
		if( SteerBoneAxis == AXIS_X )
			SteerRot = FRotator(0, 0, SteerBoneAngle);
		else if( SteerBoneAxis == AXIS_Y )
			SteerRot = FRotator(SteerBoneAngle, 0, 0);
		else
			SteerRot = FRotator(0, SteerBoneAngle, 0);
		inst->SetBoneDirection(SteerBoneName, SteerRot, FVector(0, 0, 0), 1.0f, 0);
	}

	return TickDid;

	unguard;
}

// The server's brakes, gas, handbrake and gear from the driver's throttle and the car's speed. An empty car brakes in
// first gear; a car that is not online takes no input. (CE Vehicles.dll 0x10002230)
void ASCar::ProcessCarInput()
{
	guard(ASCar::ProcessCarInput);

	// Upside down the forward speed means nothing: take it as moving forwards.
	if( bIsInverted )
		ForwardVel = 2.0f * StopThreshold;

	UBOOL bReverse = false;

	if( NumPassengers == 0 )
	{
		Gear = 1;
		OutputBrake = 1.0f;
		return;
	}

	if( !Cast<ASVehicle>(this)->OnLine )
	{
		Steering = 0;
		Throttle = 0;
	}

	if( Throttle > 0.01f )
	{
		// Forwards: brake first when rolling backwards, else drive.
		if( ForwardVel < -StopThreshold )
		{
			bReverse = true;
			OutputBrake = Abs(Throttle);
			bIsDriving = false;
		}
		else
		{
			OutputBrake = 0.0f;
			bIsDriving = true;
		}
		KWake();
	}
	else if( Throttle < -0.01f )
	{
		// Backwards: reverse when slow enough, else a player brakes.
		if( ForwardVel < StopThreshold )
		{
			bReverse = true;
			OutputBrake = 0.0f;
		}
		else if( IsHumanControlled() )
			OutputBrake = Abs(Throttle);
		bIsDriving = true;
		KWake();
	}
	else
	{
		// Neither: brakes on when stopped, else coast (in reverse when rolling backwards).
		if( Abs(ForwardVel) < StopThreshold )
			OutputBrake = 1.0f;
		else
		{
			OutputBrake = 0.0f;
			if( ForwardVel < -StopThreshold )
				bReverse = true;
		}
		bIsDriving = false;
	}

	// The handbrake: braking while turning, going forwards fast or with it already on.
	if( (ForwardVel > HandbrakeThresh || OutputHandbrake) && Abs(ActualSteering) > 0.01f && OutputBrake > 0.0f )
		OutputHandbrake = true;
	else
		OutputHandbrake = false;

	// No gas while braking.
	if( OutputBrake > 0.0f )
		OutputGas = 0.0f;
	else
		OutputGas = Abs(Throttle);

	ChangeGear(bReverse);

	unguard;
}

// Into reverse, out of it into first, or a gear up or down at the change points (four forward gears).
// (CE Vehicles.dll 0x10001340)
void ASCar::ChangeGear(UBOOL bReverse)
{
	if( bReverse )
	{
		if( Gear != 0 )
			Gear = 0;
		return;
	}
	if( Gear == 0 )
	{
		Gear = 1;
		return;
	}
	if( EngineRPM > ChangeUpPoint && Gear < 4 )
		Gear++;
	else if( EngineRPM < ChangeDownPoint && Gear > 1 )
		Gear--;
}

// The server's state of an awake car, for the clients: the chassis' rigid body and the brakes, gas, gear and
// steering. (CE Vehicles.dll 0x100025a0)
void ASCar::PackState()
{
	guard(ASCar::PackState);

	if( !KIsAwake() )
		return;

	FKRigidBodyState RBState;
	KGetRigidBodyState(&RBState);

	CarState.ChassisPosition = RBState.Position;
	CarState.ChassisQuaternion = RBState.Quaternion;
	CarState.ChassisLinVel = RBState.LinVel;
	CarState.ChassisAngVel = RBState.AngVel;

	CarState.ServerHandbrake = OutputHandbrake;
	CarState.ServerGas = OutputGas;
	CarState.ServerBrake = OutputBrake;
	CarState.ServerGear = Gear;
	CarState.ServerSteering = Steering;
	CarState.bNewState = 1;

	bNetDirty = true;

	unguard;
}

// A client takes a new state from the server: the chassis' rigid body (for KUpdateState) and the brakes, gas, gear
// and steering. (CE Vehicles.dll 0x10001140)
void ASCar::PostNetReceive()
{
	guard(ASCar::PostNetReceive);

	Super::PostNetReceive();

	if( CarState.bNewState )
	{
		ForceRefreshTime = GetLevel()->GetLevelInfo()->TimeSeconds + ForceRefreshInterval;

		ChassisState.Position = CarState.ChassisPosition;
		ChassisState.Quaternion = CarState.ChassisQuaternion;
		ChassisState.LinVel = CarState.ChassisLinVel;
		ChassisState.AngVel = CarState.ChassisAngVel;
		bNewCarState = true;

		OutputHandbrake = (INT)CarState.ServerHandbrake;
		OutputBrake = CarState.ServerBrake;
		OutputGas = CarState.ServerGas;
		Gear = CarState.ServerGear;
		Steering = CarState.ServerSteering;

		CarState.bNewState = 0;
	}

	unguard;
}

IMPLEMENT_CLASS(ASCar);
