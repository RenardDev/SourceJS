"use strict";

function ReadPosition(Position) {
	if (!Position || (typeof Position !== "object")) {
		throw new TypeError("Zone position must have finite X, Y, and Z coordinates.");
	}

	const { X: dblX, Y: dblY, Z: dblZ } = Position;
	if (!Number.isFinite(dblX) || !Number.isFinite(dblY) || !Number.isFinite(dblZ)) {
		throw new TypeError("Zone position must have finite X, Y, and Z coordinates.");
	}

	return { X: dblX, Y: dblY, Z: dblZ };
}

function CreateBoxZone(FirstCorner, SecondCorner) {
	const FirstPosition = ReadPosition(FirstCorner);
	const SecondPosition = ReadPosition(SecondCorner);

	const Minimum = Object.freeze({
		X: Math.min(FirstPosition.X, SecondPosition.X),
		Y: Math.min(FirstPosition.Y, SecondPosition.Y),
		Z: Math.min(FirstPosition.Z, SecondPosition.Z),
	});
	const Maximum = Object.freeze({
		X: Math.max(FirstPosition.X, SecondPosition.X),
		Y: Math.max(FirstPosition.Y, SecondPosition.Y),
		Z: Math.max(FirstPosition.Z, SecondPosition.Z),
	});

	return Object.freeze({
		Minimum,
		Maximum,
		Contains(Position) {
			const { X: dblX, Y: dblY, Z: dblZ } = ReadPosition(Position);

			return (dblX >= Minimum.X) && (dblX <= Maximum.X)
				&& (dblY >= Minimum.Y) && (dblY <= Maximum.Y)
				&& (dblZ >= Minimum.Z) && (dblZ <= Maximum.Z);
		},
	});
}

function CreateSphereZone(Center, dblRadius) {
	if (!Number.isFinite(dblRadius) || (dblRadius < 0)) {
		throw new RangeError("Zone radius must be finite and nonnegative.");
	}

	const Origin = Object.freeze(ReadPosition(Center));

	return Object.freeze({
		Center: Origin,
		Radius: dblRadius,
		Contains(Position) {
			const { X: dblX, Y: dblY, Z: dblZ } = ReadPosition(Position);

			return Math.hypot(dblX - Origin.X, dblY - Origin.Y, dblZ - Origin.Z) <= dblRadius;
		},
	});
}

function CreateZoneTracker(Zone) {
	if (!Zone || (typeof Zone.Contains !== "function")) {
		throw new TypeError("CreateZoneTracker expects a zone with a Contains method.");
	}

	let setPreviousSubjectIDs = new Set();
	let bUpdating = false;

	function Update(vecSubjects) {
		if (!Array.isArray(vecSubjects) || bUpdating) {
			throw new TypeError("Zone update requires an array and cannot be reentered.");
		}

		bUpdating = true;
		try {
			const setSeenSubjectIDs = new Set();
			const setCurrentSubjectIDs = new Set();
			const vecEnteredSubjectIDs = [];

			for (const Subject of vecSubjects) {
				const SubjectID = Subject?.ID;
				const bValidSubjectID = ((typeof SubjectID === "string") && (SubjectID.length !== 0)) || (Number.isSafeInteger(SubjectID) && (SubjectID >= 0));
				if (!bValidSubjectID || setSeenSubjectIDs.has(SubjectID)) {
					throw new TypeError("Zone subjects must have unique string or nonnegative integer IDs.");
				}

				setSeenSubjectIDs.add(SubjectID);
				if (Zone.Contains(Subject.Position)) {
					setCurrentSubjectIDs.add(SubjectID);
					if (!setPreviousSubjectIDs.has(SubjectID)) {
						vecEnteredSubjectIDs.push(SubjectID);
					}
				}
			}

			const vecExitedSubjectIDs = [];
			for (const SubjectID of setPreviousSubjectIDs) {
				if (!setCurrentSubjectIDs.has(SubjectID)) {
					vecExitedSubjectIDs.push(SubjectID);
				}
			}

			setPreviousSubjectIDs = setCurrentSubjectIDs;

			return { Entered: vecEnteredSubjectIDs, Exited: vecExitedSubjectIDs, Inside: [...setCurrentSubjectIDs] };
		} finally {
			bUpdating = false;
		}
	}

	return Object.freeze({ Update });
}

module.exports = { CreateBoxZone, CreateSphereZone, CreateZoneTracker };
