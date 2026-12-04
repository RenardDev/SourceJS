"use strict";

const g_flDigitSpacing = 5.5;
const g_flSpineClearance = 35;
const g_flRearCameraYawOffsetDegrees = 180;

function BuildDigitLayout(unTotal, SpinePosition, flViewYawDegrees) {
	const strTotal = String(unTotal);
	const flCenterIndex = (strTotal.length - 1) / 2;
	const flCameraYawDegrees = flViewYawDegrees + g_flRearCameraYawOffsetDegrees;
	const flCameraYawRadians = (flCameraYawDegrees * Math.PI) / 180;
	const flRightX = -Math.sin(flCameraYawRadians);
	const flRightY = Math.cos(flCameraYawRadians);
	const vecDigits = [];
	for (let unIndex = 0; unIndex < strTotal.length; ++unIndex) {
		const flOffset = (unIndex - flCenterIndex) * g_flDigitSpacing;
		vecDigits.push({
			Digit: Number(strTotal[unIndex]),
			Offset: flOffset,
			Yaw: flCameraYawDegrees,
			Position: {
				X: SpinePosition.X + (flRightX * flOffset),
				Y: SpinePosition.Y + (flRightY * flOffset),
				Z: SpinePosition.Z + g_flSpineClearance,
			},
		});
	}

	return vecDigits;
}

module.exports = { BuildDigitLayout };
