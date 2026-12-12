const EARTH_RADIUS = 6371007.2
const rad = (value) => value * Math.PI / 180
const deg = (value) => value * 180 / Math.PI
const wrapLongitude = (value) => (((value + 180) % 360 + 360) % 360) - 180

class Coordinate {
    constructor(latitude = NaN, longitude = NaN, altitude = NaN){
        this.latitude = Number(latitude)
        this.longitude = Number(longitude)
        this.altitude = Number(altitude)
    }

    get isValid(){
        return Number.isFinite(this.latitude) && this.latitude >= -90 && this.latitude <= 90
            && Number.isFinite(this.longitude) && this.longitude >= -180 && this.longitude <= 180
    }

    distanceTo(other){
        let target = asCoordinate(other)
        if(!this.isValid || !target.isValid) return 0
        let dLat = rad(target.latitude - this.latitude)
        let dLon = rad(target.longitude - this.longitude)
        let h = Math.sin(dLat / 2) ** 2 + Math.cos(rad(this.latitude)) * Math.cos(rad(target.latitude)) * Math.sin(dLon / 2) ** 2
        return 2 * EARTH_RADIUS * Math.asin(Math.min(1, Math.sqrt(h)))
    }

    azimuthTo(other){
        let target = asCoordinate(other)
        if(!this.isValid || !target.isValid) return 0
        let p1 = rad(this.latitude), p2 = rad(target.latitude), dLon = rad(target.longitude - this.longitude)
        let y = Math.sin(dLon) * Math.cos(p2)
        let x = Math.cos(p1) * Math.sin(p2) - Math.sin(p1) * Math.cos(p2) * Math.cos(dLon)
        return (deg(Math.atan2(y, x)) + 360) % 360
    }

    atDistanceAndAzimuth(distance, azimuth = 0, distanceUp = 0){
        if(!this.isValid) return new Coordinate()
        let d = Number(distance) / EARTH_RADIUS, bearing = rad(Number(azimuth)), p1 = rad(this.latitude)
        let p2 = Math.asin(Math.sin(p1) * Math.cos(d) + Math.cos(p1) * Math.sin(d) * Math.cos(bearing))
        let dLon = Math.atan2(Math.sin(bearing) * Math.sin(d) * Math.cos(p1), Math.cos(d) - Math.sin(p1) * Math.sin(p2))
        return new Coordinate(deg(p2), wrapLongitude(this.longitude + deg(dLon)), this.altitude + Number(distanceUp))
    }

    toString(){ return this.latitude + ', ' + this.longitude }
}

function asCoordinate(value){
    if(value instanceof Coordinate) return new Coordinate(value.latitude, value.longitude, value.altitude)
    if(value && typeof value === 'object' && 'latitude' in value && 'longitude' in value)
        return new Coordinate(value.latitude, value.longitude, value.altitude === undefined ? NaN : value.altitude)
    return new Coordinate()
}

const QtPositioning = {
    coordinate(latitude, longitude, altitude){ return new Coordinate(latitude, longitude, altitude) },
}

module.exports = { Coordinate, asCoordinate, QtPositioning, EARTH_RADIUS }
