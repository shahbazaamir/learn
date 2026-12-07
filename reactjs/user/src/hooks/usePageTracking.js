/**
 * usePageTracking.js
 *
 * Fires a GA4 page_view hit whenever the React Router location changes.
 * Mount this hook once inside a component that is rendered inside
 * <BrowserRouter> (e.g. the root <App> or a layout wrapper).
 *
 * Usage:
 *   import usePageTracking from './hooks/usePageTracking';
 *   function Root() {
 *     usePageTracking();
 *     return <Outlet />;
 *   }
 */
import { useEffect } from 'react';
import { useLocation } from 'react-router-dom';
import { trackPageView } from '../analytics';

// Map path patterns to readable titles shown in GA reports
const PAGE_TITLES = {
  '/': 'Home',
  '/address': 'Address Book',
  '/employee': 'Employees',
  '/otp': 'OTP Verification',
  '/cart': 'Shopping Cart',
  '/products': 'Products',
  '/edit-products': 'Edit Products',
  '/product-search': 'Product Search',
  '/product-actions': 'Product Actions',
  '/video': 'Video Player',
  '/hls-video': 'HLS Video Player',
};

function getTitleForPath(pathname) {
  // Exact match first
  if (PAGE_TITLES[pathname]) return PAGE_TITLES[pathname];

  // Dynamic segments — e.g. /employee/42
  if (pathname.startsWith('/employee/')) return 'Employee Detail';

  return pathname; // fallback: use the raw path
}

export default function usePageTracking() {
  const location = useLocation();

  useEffect(() => {
    const title = getTitleForPath(location.pathname);
    trackPageView(location.pathname + location.search, title);
  }, [location]);
}
