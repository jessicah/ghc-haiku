-----------------------------------------------------------------------------
-- |
-- Module      :  GHC.Internal.Data.String.Interpolate
-- Copyright   :  (c) The University of Glasgow 2024
-- License     :  BSD-style (see the file libraries/base/LICENSE)
--
-- Maintainer  :  libraries@haskell.org
-- Stability   :  stable
-- Portability :  portable
--
-- The machinery behind -XStringInterpolation
--
-----------------------------------------------------------------------------
{-# LANGUAGE CPP #-}
{-# LANGUAGE DerivingStrategies #-}
{-# LANGUAGE FlexibleContexts #-}
{-# LANGUAGE FlexibleInstances #-}
{-# LANGUAGE GeneralizedNewtypeDeriving #-}
{-# LANGUAGE RankNTypes #-}
{-# LANGUAGE TypeFamilies #-}

module GHC.Internal.Data.String.Interpolate (
  SimpleStringInterpolator,
  StringInterpolator (..),
  interpolateString,
  Interpolate (..),
) where

import GHC.Internal.Base
import GHC.Internal.Data.Maybe (Maybe (..))
import GHC.Internal.Data.Monoid (Endo (..))
import GHC.Internal.Data.Ord ((>))
import GHC.Internal.Data.String (IsString, fromString)
import GHC.Internal.Show (showsPrec)
import GHC.Internal.Types

type SimpleStringInterpolator s =
  ( (forall a. Interpolate a => a -> InterpolatorBuilder s)
    -> (String -> InterpolatorBuilder s)
    -> (InterpolatorBuilder s -> InterpolatorBuilder s -> InterpolatorBuilder s)
    -> InterpolatorBuilder s
    -> InterpolatorBuilder s
  )
  -> s

interpolateString :: (StringInterpolator s) => SimpleStringInterpolator s
interpolateString f =
  interpolateFinalize $
    f
      interpolate -- convert
      fromString  -- raw
      mappend     -- append
      mempty      -- empty
{-# INLINE interpolateString #-}

class
  ( IsString (InterpolatorBuilder s)
  , Monoid (InterpolatorBuilder s)
  ) => StringInterpolator s where
  type InterpolatorBuilder s
  interpolateFinalize :: InterpolatorBuilder s -> s

newtype StringBuilder = StringBuilder (Endo String)
  deriving newtype (Semigroup, Monoid)
instance IsString StringBuilder where
  fromString s = StringBuilder (Endo (s <>))

instance StringInterpolator String where
  type InterpolatorBuilder String = StringBuilder
  interpolateFinalize (StringBuilder (Endo f)) = f ""

class Interpolate a where
  {-# MINIMAL interpolate | interpolatePrec #-}

  interpolate :: (IsString s, Monoid s) => a -> s
  interpolate = interpolatePrec 0

  interpolatePrec :: (IsString s, Monoid s) => Int -> a -> s
  interpolatePrec _ = interpolate

instance Interpolate String where
  interpolatePrec _ = fromString
instance Interpolate Char where
  interpolatePrec _ c = fromString [c]

#define INTERPOLATE_WITH_SHOW(a) \
  instance Interpolate a where \
    interpolatePrec d x = fromString (showsPrec d x "")
INTERPOLATE_WITH_SHOW(Int)
INTERPOLATE_WITH_SHOW(Double)
INTERPOLATE_WITH_SHOW(Bool)
-- FIXME(bchinn): More instances

instance Interpolate a => Interpolate (Maybe a) where
  interpolatePrec _ Nothing = fromString "Nothing"
  interpolatePrec d (Just a) = fromString "Just " <> parens (interpolatePrec 11 a)
    where
      parens s = if d > 10 then fromString "(" <> s <> fromString ")" else s
