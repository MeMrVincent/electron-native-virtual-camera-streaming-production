/**
 * config/brand.config.js
 * Single source of truth for tenant/brand settings, including camera name, product name, and App ID.
 */
module.exports = {
  demo: {
    name: 'demo',
    author: 'Vincent Demo',
    productName: 'Vincent Virtual Camera Demo',
    appId: 'com.vincent.vcam.demo',
    cameraName: 'vincent-native-visual-camera-demo-v1'
  },
  diy: {
    name: 'diy',
    author: 'Diy Studio',
    productName: 'Diy Virtual Camera Studio',
    appId: 'com.Diy.vcam.studio',
    cameraName: 'diy-native-visual-camera-name'
  }
  // Add more tenants here when needed, for example:
  // forgame: {
  //   name: 'forgame',
  //   author: 'ForGame',
  //   productName: 'ForGame Virtual Camera Studio',
  //   appId: 'com.forgame.vcam.studio',
  //   cameraName: 'forgame-native-visual-camera-v1'
  // }
};
