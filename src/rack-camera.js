import { api } from './api';

export async function rackCamera(signal) {
 const photo = await api('/aquaponics/camera', undefined, 'GET', {signal});
 return {
  ...photo,
  image: photo.has_photo && !photo.stale
    ? '/api/aquaponics/camera/image?sha=' + encodeURIComponent(photo.sha256)
    : null,
 };
}
